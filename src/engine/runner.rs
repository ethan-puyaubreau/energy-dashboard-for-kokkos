//! Launch of an application instrumented with the energy connector.

use anyhow::{Context, Result};
use std::fs::{self, OpenOptions};
use std::path::Path;
use std::process::Command;
use tempfile::tempdir;

use crate::parser::trace_dirs;
use crate::{analyze_and_report, print_stdout};

/// MPI rank of this process, from the variables the connector reads, in the same order.
fn own_rank() -> Option<u32> {
    [
        "OMPI_COMM_WORLD_RANK",
        "PMI_RANK",
        "MV2_COMM_WORLD_RANK",
        "SLURM_PROCID",
    ]
    .iter()
    .find_map(|var| std::env::var(var).ok().filter(|value| !value.is_empty()))
    .and_then(|value| value.parse().ok())
}

/// Refuse a directory that already holds a trace, its files would mix with the new ones.
///
/// When `run` is itself started once per rank, the other ranks may already be writing to
/// their own subdirectory, so only the one of this rank is checked.
fn check_no_older_trace(dir: &Path) -> Result<()> {
    let own_dir = own_rank().map(|rank| dir.join(format!("rank_{rank}")));
    let older = trace_dirs(dir)
        .into_iter()
        .filter(|d| d.join("events.csv").exists())
        .find(|d| d == dir || own_dir.as_ref().is_none_or(|own| d == own));
    if let Some(older) = older {
        anyhow::bail!(
            "{} already holds a trace. Delete it or choose another directory.",
            older.display()
        );
    }
    Ok(())
}

/// Check that an export can be written to `path`, so that a typo is found before a long run.
fn check_export_path(path: &Path) -> Result<()> {
    let existed = path.exists();
    OpenOptions::new()
        .append(true)
        .create(true)
        .open(path)
        .with_context(|| format!("Cannot write to {}", path.display()))?;
    if !existed {
        // Another rank checking the same path may have removed the file already
        let _ = fs::remove_file(path);
    }
    Ok(())
}

/// Run a command instrumented with the Kokkos energy connector library.
///
/// Returns the exit code of the application, even when the analysis fails: a batch job then
/// sees the result of the application itself. The trace of a failed application is still
/// analyzed when it can be loaded.
/// Raw trace files are kept in `keep_trace` when given, otherwise they are
/// written to a temporary directory, removed on exit unless the analysis fails.
/// `keep_trace` must not hold an older trace.
///
/// An error is returned only when the application was not launched.
pub fn run_instrumented_command(
    lib_path: &Path,
    app_args: &[String],
    keep_trace: Option<&Path>,
    perfetto: Option<&Path>,
    report_html: Option<&Path>,
) -> Result<i32> {
    if app_args.is_empty() {
        anyhow::bail!(
            "No command specified to run. Usage: energy-dashboard-for-kokkos run --lib <LIB> -- <APP> [ARGS...]"
        );
    }

    for path in [perfetto, report_html].into_iter().flatten() {
        check_export_path(path)?;
    }

    let mut tmp_dir = None;
    let trace_path = match keep_trace {
        Some(dir) => {
            check_no_older_trace(dir)?;
            fs::create_dir_all(dir)
                .with_context(|| format!("Failed to create trace directory: {}", dir.display()))?;
            dir
        }
        None => {
            let dir = tempdir().context("Failed to create temporary trace directory")?;
            tmp_dir.insert(dir).path()
        }
    };

    let exe = &app_args[0];
    let args = &app_args[1..];

    print_stdout(&format!(
        "  [energy-dashboard-for-kokkos] Launching instrumented application: {exe}\n  [energy-dashboard-for-kokkos] Using connector: {}\n",
        lib_path.display()
    ))?;
    if let Some(dir) = keep_trace {
        print_stdout(&format!(
            "  [energy-dashboard-for-kokkos] Keeping raw trace in: {}\n",
            dir.display()
        ))?;
    }

    let mut cmd = Command::new(exe);
    cmd.args(args);
    cmd.env("KOKKOS_TOOLS_LIBS", lib_path);
    cmd.env("KOKKOS_TOOLS_OUTPUT_PATH", trace_path);

    let status = cmd
        .status()
        .with_context(|| format!("Failed to execute process: {}", exe))?;

    if !status.success() {
        eprintln!(
            "  [energy-dashboard-for-kokkos] Warning: application exited with status: {}",
            status
        );
    }

    // A process killed by a signal has no exit code
    let code = status.code().unwrap_or(1);

    let analysis = print_stdout(
        "\n  [energy-dashboard-for-kokkos] Application finished. Analyzing trace...\n",
    )
    .map_err(anyhow::Error::from)
    .and_then(|()| analyze_and_report(trace_path, perfetto, report_html));

    if let Err(err) = analysis {
        eprintln!("  [energy-dashboard-for-kokkos] Could not analyze trace: {err:#}");
        // The run may have taken hours: do not lose its trace
        if fs::read_dir(trace_path).is_ok_and(|mut files| files.next().is_some()) {
            eprintln!(
                "  [energy-dashboard-for-kokkos] Trace kept in: {}",
                trace_path.display()
            );
            if let Some(dir) = tmp_dir {
                let _ = dir.keep();
            }
        }
    }
    Ok(code)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_application_exit_code_is_returned() {
        let app = if cfg!(windows) {
            ["cmd", "/C", "exit 3"]
        } else {
            ["sh", "-c", "exit 3"]
        }
        .map(String::from);
        let code =
            run_instrumented_command(Path::new("unused.so"), &app, None, None, None).unwrap();
        assert_eq!(code, 3);
    }
}
