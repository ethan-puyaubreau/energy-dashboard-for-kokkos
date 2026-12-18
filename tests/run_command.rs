//! Tests of the `run` command, with a shell command in place of the Kokkos application.

use std::path::{Path, PathBuf};
use std::process::{Command, Output};

/// Shell command that copies files of the `synthetic_run` fixture to the trace directory,
/// as the connector writes them there.
fn write_trace(files: &str) -> Vec<String> {
    let fixture: PathBuf = [
        env!("CARGO_MANIFEST_DIR"),
        "tests",
        "fixtures",
        "synthetic_run",
    ]
    .iter()
    .collect();
    let source = fixture.join(files).display().to_string();
    if cfg!(windows) {
        let target = "%KOKKOS_TOOLS_OUTPUT_PATH%".to_string();
        vec!["cmd".into(), "/C".into(), "copy".into(), source, target]
    } else {
        let script = format!("cp {source} \"$KOKKOS_TOOLS_OUTPUT_PATH\"");
        vec!["sh".into(), "-c".into(), script]
    }
}

/// Run `app` with the given options. Temporary traces go to a directory inside `out`.
fn run(out: &Path, options: &[&str], app: &[String]) -> Output {
    run_rank(None, out, options, app)
}

/// Same as [`run`], started by Slurm as the given rank.
fn run_rank(rank: Option<&str>, out: &Path, options: &[&str], app: &[String]) -> Output {
    let tmp = out.join("tmp");
    std::fs::create_dir_all(&tmp).unwrap();
    let mut cmd = Command::new(env!("CARGO_BIN_EXE_energy-dashboard-for-kokkos"));
    for var in [
        "OMPI_COMM_WORLD_RANK",
        "PMI_RANK",
        "MV2_COMM_WORLD_RANK",
        "SLURM_PROCID",
    ] {
        cmd.env_remove(var);
    }
    if let Some(rank) = rank {
        cmd.env("SLURM_PROCID", rank);
    }
    cmd.envs(["TMPDIR", "TMP", "TEMP"].map(|var| (var, &tmp)))
        .args(["run", "--lib", "unused.so"])
        .args(options)
        .arg("--")
        .args(app)
        .output()
        .unwrap()
}

fn stderr(output: &Output) -> String {
    String::from_utf8_lossy(&output.stderr).into_owned()
}

#[test]
fn bad_export_path_is_refused_before_the_launch() {
    let out = tempfile::tempdir().unwrap();
    let trace = out.path().join("trace");
    let report = out.path().join("missing").join("report.html");

    for option in ["--report", "--perfetto"] {
        let options = [
            "--keep-trace",
            trace.to_str().unwrap(),
            option,
            report.to_str().unwrap(),
        ];
        let output = run(out.path(), &options, &write_trace("*.csv"));

        assert!(!output.status.success());
        assert!(stderr(&output).contains("report.html"));
        assert!(!trace.join("events.csv").exists(), "the app was launched");
    }
}

#[test]
fn checking_the_export_paths_leaves_no_file() {
    let out = tempfile::tempdir().unwrap();
    let report = out.path().join("report.html");
    let app = if cfg!(windows) {
        ["cmd", "/C", "exit 3"]
    } else {
        ["sh", "-c", "exit 3"]
    };
    let output = run(
        out.path(),
        &["--report", report.to_str().unwrap()],
        &app.map(String::from),
    );

    assert_eq!(output.status.code(), Some(3));
    assert!(!report.exists());
}

#[test]
fn failed_analysis_keeps_the_trace_and_the_exit_code() {
    let out = tempfile::tempdir().unwrap();
    // Without power samples, the trace cannot be analyzed.
    let output = run(out.path(), &[], &write_trace("events.csv"));

    assert_eq!(output.status.code(), Some(0));
    let stderr = stderr(&output);
    assert!(stderr.contains("Could not analyze trace"), "{stderr}");
    let (_, kept) = stderr.split_once("Trace kept in: ").expect(&stderr);
    assert!(Path::new(kept.trim()).join("events.csv").exists());
}

#[test]
fn temporary_trace_is_removed_after_the_report() {
    let out = tempfile::tempdir().unwrap();
    let output = run(out.path(), &[], &write_trace("*.*"));

    assert_eq!(output.status.code(), Some(0));
    assert!(String::from_utf8_lossy(&output.stdout).contains("MainLoop"));
    let left = std::fs::read_dir(out.path().join("tmp")).unwrap().count();
    assert_eq!(left, 0);
}

#[test]
fn directory_with_an_older_trace_is_refused() {
    for old in ["", "rank_3"] {
        let out = tempfile::tempdir().unwrap();
        let trace = out.path().join("trace");
        std::fs::create_dir_all(trace.join(old)).unwrap();
        std::fs::write(trace.join(old).join("events.csv"), "old").unwrap();

        let options = ["--keep-trace", trace.to_str().unwrap()];
        let output = run(out.path(), &options, &write_trace("*.csv"));

        assert!(!output.status.success());
        assert!(stderr(&output).contains("already holds a trace"));
        let events = std::fs::read_to_string(trace.join(old).join("events.csv")).unwrap();
        assert_eq!(events, "old", "the old trace was changed");
        assert!(!trace.join("power_samples.csv").exists());
    }
}

#[test]
fn ranks_started_one_by_one_can_share_a_directory() {
    // As with `srun energy-dashboard-for-kokkos run`: rank 0 has already written its trace.
    let fixture = concat!(
        env!("CARGO_MANIFEST_DIR"),
        "/tests/fixtures/multi_rank_run/rank_2"
    );
    let out = tempfile::tempdir().unwrap();
    let trace = out.path().join("trace");
    std::fs::create_dir_all(trace.join("rank_0")).unwrap();
    for file in ["events.csv", "power_samples.csv"] {
        std::fs::copy(
            Path::new(fixture).join(file),
            trace.join("rank_0").join(file),
        )
        .unwrap();
    }

    let options = ["--keep-trace", trace.to_str().unwrap()];
    for (rank, accepted) in [("1", true), ("0", false)] {
        let output = run_rank(Some(rank), out.path(), &options, &write_trace("*.csv"));
        assert_eq!(output.status.success(), accepted, "rank {rank}");
        std::fs::remove_file(trace.join("events.csv")).ok();
    }
}
