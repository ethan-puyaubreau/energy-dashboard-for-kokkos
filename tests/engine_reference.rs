//! Reference tests of the attribution engine.
//!
//! Every expected value is worked out by hand in the comments, from the trapezoidal rule
//! and the attribution rules of the README.

use energy_dashboard_for_kokkos::engine::{analyze_trace, RegionMetrics, TraceAnalysis};
use energy_dashboard_for_kokkos::model::{DeviceDomain, Event, PowerSample, RegionCategory, Trace};
use energy_dashboard_for_kokkos::report::render_terminal_report;

/// Start of the traces, a realistic UNIX time to catch any loss of precision.
const EPOCH_NS: u64 = 1_790_000_000_000_000_000;

fn ns(sec: f64) -> u64 {
    EPOCH_NS + (sec * 1e9) as u64
}

fn region(id: u64, parent_id: u64, name: &str, start_sec: f64, end_sec: f64) -> Event {
    Event {
        id,
        parent_id,
        name: name.to_string(),
        category: RegionCategory::UserRegion,
        start_ns: ns(start_sec),
        end_ns: ns(end_sec),
    }
}

/// Power samples of one device, from (seconds, Watts) pairs.
fn series(domain: DeviceDomain, device_id: u32, points: &[(f64, f64)]) -> Vec<PowerSample> {
    points
        .iter()
        .map(|&(sec, power_watts)| PowerSample {
            timestamp_ns: ns(sec),
            domain,
            device_id,
            power_watts,
            energy_joules: None,
        })
        .collect()
}

fn gpu(points: &[(f64, f64)]) -> Vec<PowerSample> {
    series(DeviceDomain::Gpu, 0, points)
}

/// Analyze a trace and check that each Joule is counted exactly once.
fn analyze(events: Vec<Event>, samples: Vec<PowerSample>) -> TraceAnalysis {
    let analysis = analyze_trace(&Trace::new(None, events, samples));
    let exclusive: f64 = analysis
        .regions
        .iter()
        .map(|r| r.exclusive_energy_joules)
        .sum();
    assert_close(
        exclusive + analysis.idle_energy_joules,
        analysis.total_trace_energy_joules,
    );
    analysis
}

fn find<'a>(analysis: &'a TraceAnalysis, name: &str) -> &'a RegionMetrics {
    analysis.regions.iter().find(|r| r.name == name).unwrap()
}

fn assert_close(actual: f64, expected: f64) {
    assert!(
        (actual - expected).abs() < 1e-6,
        "expected {expected}, got {actual}"
    );
}

/// Check the inclusive and exclusive energy of a block, in Joules.
fn assert_energy(analysis: &TraceAnalysis, name: &str, inclusive: f64, exclusive: f64) {
    let r = find(analysis, name);
    assert_close(r.inclusive_energy_joules, inclusive);
    assert_close(r.exclusive_energy_joules, exclusive);
}

#[test]
fn nested_regions_four_levels_deep() {
    // Power is 100 * t Watts, so the energy from a to b is 50 * (b^2 - a^2) Joules.
    let events = vec![
        region(1, 0, "A", 0.0, 8.0), // 50 * 64 = 3200
        region(2, 1, "B", 1.0, 7.0), // 50 * 48 = 2400
        region(3, 2, "C", 2.0, 5.0), // 50 * 21 = 1050
        region(4, 3, "D", 3.0, 4.0), // 50 * 7 = 350
        region(5, 2, "E", 5.5, 6.5), // 50 * 12 = 600
    ];
    let analysis = analyze(events, gpu(&[(0.0, 0.0), (8.0, 800.0)]));

    assert_energy(&analysis, "A", 3200.0, 800.0); // minus B
    assert_energy(&analysis, "B", 2400.0, 750.0); // minus C and E
    assert_energy(&analysis, "C", 1050.0, 700.0); // minus D
    assert_energy(&analysis, "D", 350.0, 350.0);
    assert_energy(&analysis, "E", 600.0, 600.0);
    assert_close(find(&analysis, "A").avg_power_watts, 400.0);
    assert_close(find(&analysis, "B").energy_percentage, 750.0 / 32.0);
}

#[test]
fn trapezoids_with_uneven_samples() {
    // Energy between samples: 100, 100, 625 and 200 J, 1025 J in total.
    let samples = gpu(&[
        (0.0, 100.0),
        (1.0, 100.0),
        (1.5, 300.0),
        (4.0, 200.0),
        (6.0, 0.0),
    ]);
    let events = vec![
        // 0.5 s at 100 W, two whole intervals, then 1 s from 200 W to 100 W
        region(1, 0, "Wide", 0.5, 5.0), // 50 + 100 + 625 + 150 = 925
        // Inside one interval, from 280 W to 240 W
        region(2, 1, "Narrow", 2.0, 3.0), // 260
    ];
    let analysis = analyze(events, samples);

    assert_energy(&analysis, "Wide", 925.0, 665.0);
    assert_energy(&analysis, "Narrow", 260.0, 260.0);
    assert_close(analysis.total_trace_energy_joules, 1025.0);
    assert_close(analysis.idle_energy_joules, 100.0); // 50 J on each side
    assert_close(analysis.idle_duration_sec, 1.5);
}

#[test]
fn regions_outside_the_sampled_range_hold_the_nearest_sample() {
    // Sampled from 2 s to 4 s only: 100 W before, 300 W after.
    let events = vec![
        region(1, 0, "Before", 0.0, 1.0),      // 100
        region(2, 0, "AcrossStart", 1.0, 3.0), // 100 + 150
        region(3, 0, "AcrossEnd", 3.0, 5.0),   // 250 + 300
        region(4, 0, "After", 5.0, 6.0),       // 300
    ];
    let analysis = analyze(events, gpu(&[(2.0, 100.0), (4.0, 300.0)]));

    assert_energy(&analysis, "Before", 100.0, 100.0);
    assert_energy(&analysis, "AcrossStart", 250.0, 250.0);
    assert_energy(&analysis, "AcrossEnd", 550.0, 550.0);
    assert_energy(&analysis, "After", 300.0, 300.0);
    assert_close(analysis.total_trace_duration_sec, 6.0);
    assert_close(analysis.total_trace_energy_joules, 1200.0);
}

#[test]
fn zero_length_events_get_no_energy() {
    let events = vec![
        region(1, 0, "Parent", 0.0, 2.0),
        region(2, 1, "Empty", 1.0, 1.0),
        region(3, 1, "Empty", 2.0, 2.0),
        region(4, 1, "Kernel", 1.0, 2.0),
        region(5, 0, "Empty", 3.0, 3.0),
    ];
    let analysis = analyze(events, gpu(&[(0.0, 100.0), (4.0, 100.0)]));

    assert_energy(&analysis, "Parent", 200.0, 100.0);
    assert_energy(&analysis, "Kernel", 100.0, 100.0);
    assert_energy(&analysis, "Empty", 0.0, 0.0);
    assert_eq!(find(&analysis, "Empty").call_count, 3);
    assert_eq!(find(&analysis, "Empty").avg_power_watts, 0.0);
    assert_close(analysis.idle_energy_joules, 200.0);
}

#[test]
fn overlapping_events_of_two_threads_share_energy() {
    let events = vec![
        // First thread
        region(1, 0, "A", 0.0, 4.0),
        region(2, 1, "AChild", 1.0, 3.0),
        // Second thread
        region(3, 0, "B", 2.0, 5.0),
    ];
    let analysis = analyze(events, gpu(&[(0.0, 100.0), (5.0, 100.0)]));

    // Second by second: A, AChild, AChild and B, A and B, B
    assert_energy(&analysis, "A", 300.0, 150.0);
    assert_energy(&analysis, "AChild", 150.0, 150.0);
    assert_energy(&analysis, "B", 200.0, 200.0);
    assert_close(analysis.idle_energy_joules, 0.0);
}

#[test]
fn devices_with_their_own_sampling_times_are_summed() {
    // The window is 0 s to 4 s. The second GPU is sampled from 1 s to 3 s only.
    let mut samples = gpu(&[(0.0, 100.0), (1.5, 100.0), (4.0, 100.0)]);
    samples.extend(series(DeviceDomain::Gpu, 1, &[(1.0, 0.0), (3.0, 200.0)]));
    samples.extend(series(DeviceDomain::CpuPkg, 0, &[(0.5, 50.0), (3.5, 50.0)]));
    let analysis = analyze(vec![region(1, 0, "Step", 2.0, 4.0)], samples);

    // GPU 0: 200, GPU 1: 150 up to 3 s then 200, CPU: 100
    assert_energy(&analysis, "Step", 650.0, 650.0);

    let devices: Vec<_> = analysis
        .devices
        .iter()
        .map(|d| (d.domain, d.device_id, d.energy_joules.round()))
        .collect();
    assert_eq!(
        devices,
        vec![
            (DeviceDomain::Gpu, 0, 400.0),
            (DeviceDomain::CpuPkg, 0, 200.0),
            (DeviceDomain::Gpu, 1, 400.0), // 0 + 200 + 200
        ]
    );
    assert_close(analysis.total_trace_energy_joules, 1000.0);
}

#[test]
fn recursive_region_is_counted_once() {
    let events = vec![
        region(1, 0, "solve", 0.0, 6.0),
        region(2, 1, "solve", 1.0, 5.0),
        region(3, 2, "solve", 2.0, 3.0),
        region(4, 0, "solve", 7.0, 8.0),
    ];
    let analysis = analyze(events, gpu(&[(0.0, 100.0), (8.0, 100.0)]));

    // The region is active from 0 s to 6 s and from 7 s to 8 s.
    assert_energy(&analysis, "solve", 700.0, 700.0);
    let solve = find(&analysis, "solve");
    assert_eq!(solve.call_count, 4);
    assert_close(solve.total_duration_sec, 7.0);
    assert_close(solve.avg_power_watts, 100.0);
}

#[test]
fn recursion_through_another_region_is_counted_once() {
    let events = vec![
        region(1, 0, "f", 0.0, 6.0),
        region(2, 1, "g", 1.0, 5.0),
        region(3, 2, "f", 2.0, 4.0),
    ];
    let analysis = analyze(events, gpu(&[(0.0, 100.0), (6.0, 100.0)]));

    assert_energy(&analysis, "f", 600.0, 400.0); // minus 1 s to 2 s and 4 s to 5 s
    assert_energy(&analysis, "g", 400.0, 200.0);
    assert_close(find(&analysis, "f").total_duration_sec, 6.0);
}

#[test]
fn kernel_named_like_its_region_is_not_a_recursion() {
    let kernel = Event {
        category: RegionCategory::ParallelFor,
        ..region(2, 1, "solve", 1.0, 2.0)
    };
    let events = vec![region(1, 0, "solve", 0.0, 3.0), kernel];
    let analysis = analyze(events, gpu(&[(0.0, 100.0), (3.0, 100.0)]));

    let energies: Vec<_> = analysis
        .regions
        .iter()
        .map(|r| (r.category, r.inclusive_energy_joules.round()))
        .collect();
    assert_eq!(
        energies,
        vec![
            (RegionCategory::UserRegion, 300.0),
            (RegionCategory::ParallelFor, 100.0)
        ]
    );
}
#[test]
fn cyclic_parent_ids_do_not_hang() {
    let events = vec![region(1, 2, "f", 0.0, 2.0), region(2, 1, "f", 1.0, 2.0)];
    let analysis = analyze(events, gpu(&[(0.0, 100.0), (2.0, 100.0)]));

    assert_close(analysis.total_trace_energy_joules, 200.0);
}
#[test]
fn event_with_id_zero_is_not_the_parent_of_root_events() {
    let events = vec![region(0, 0, "A", 0.0, 1.0), region(1, 0, "B", 1.0, 3.0)];
    let analysis = analyze(events, gpu(&[(0.0, 100.0), (3.0, 100.0)]));

    assert_energy(&analysis, "A", 100.0, 100.0);
    assert_energy(&analysis, "B", 200.0, 200.0);
}
#[test]
fn blocks_with_equal_energy_keep_the_order_of_the_trace() {
    let names = ["h", "c", "a", "g", "e", "b", "f", "d"];
    let events = (0..8)
        .map(|i| region(i + 1, 0, names[i as usize], i as f64, i as f64 + 1.0))
        .collect();
    let analysis = analyze(events, gpu(&[(0.0, 100.0), (8.0, 100.0)]));

    let order: Vec<_> = analysis.regions.iter().map(|r| r.name.as_str()).collect();
    assert_eq!(order, names);
}

/// Render the terminal report and return its note lines.
fn notes(events: Vec<Event>, samples: Vec<PowerSample>) -> Vec<String> {
    let trace = Trace::new(None, events, samples);
    render_terminal_report(&trace, &analyze_trace(&trace))
        .lines()
        .filter_map(|line| line.trim().strip_prefix("Note: ").map(String::from))
        .collect()
}

/// One reading every 0.1 s from `from` to `to`, in tenths of a second.
fn every_tenth(device_id: u32, from: u32, to: u32) -> Vec<PowerSample> {
    let points: Vec<_> = (from..=to).map(|t| (f64::from(t) / 10.0, 100.0)).collect();
    series(DeviceDomain::Gpu, device_id, &points)
}

#[test]
fn a_single_reading_is_not_a_measurement() {
    let notes = notes(
        vec![region(1, 0, "Kernel", 0.0, 10.0)],
        gpu(&[(1.0, 300.0)]),
    );
    assert_eq!(notes.len(), 1);
    assert!(
        notes[0].starts_with("1 of 1 events overlap a gap in the power readings (longest 9.000 s)")
    );
}

#[test]
fn events_over_missing_readings_are_counted() {
    // No reading from 1 s to 9 s
    let mut samples = every_tenth(0, 0, 10);
    samples.extend(every_tenth(0, 90, 100));
    let events = vec![
        region(1, 0, "Measured", 0.0, 1.0),
        region(2, 0, "Inside", 2.0, 8.0),
        region(3, 0, "AcrossEnd", 8.5, 9.5),
        region(4, 0, "Measured", 9.5, 10.0),
    ];
    let notes = notes(events, samples);
    assert_eq!(notes.len(), 1);
    assert!(
        notes[0].starts_with("2 of 4 events overlap a gap in the power readings (longest 8.000 s)")
    );
}

#[test]
fn a_device_that_stops_answering_is_a_gap() {
    let mut samples = every_tenth(0, 0, 50);
    samples.extend(every_tenth(1, 0, 20));
    let events = vec![
        region(1, 0, "Before", 0.0, 2.0),
        region(2, 0, "After", 2.0, 5.0),
    ];
    let notes = notes(events, samples);
    assert_eq!(notes.len(), 1);
    assert!(
        notes[0].starts_with("1 of 2 events overlap a gap in the power readings (longest 3.000 s)")
    );
}

#[test]
fn late_readings_are_not_a_gap() {
    // Two readings 0.5 s apart, exactly five sampling periods
    let mut samples = every_tenth(0, 0, 10);
    samples.extend(every_tenth(0, 15, 25));
    assert!(notes(vec![region(1, 0, "Kernel", 0.0, 2.5)], samples).is_empty());
}

#[test]
fn a_gap_outside_every_event_is_not_reported() {
    let mut samples = every_tenth(0, 0, 10);
    samples.extend(every_tenth(0, 50, 60));
    let events = vec![region(1, 0, "A", 0.0, 1.0), region(2, 0, "B", 5.0, 6.0)];
    assert!(notes(events, samples).is_empty());
}
