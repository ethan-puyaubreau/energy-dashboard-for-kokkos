//! Terminal, Perfetto and HTML renderings of an analyzed trace.

pub mod html;
pub mod perfetto;
pub mod terminal;

pub use html::export_html_report;
pub use perfetto::export_perfetto_trace;
pub use terminal::{
    fence_note, gap_note, print_terminal_report, render_terminal_report, sampling_note,
};
