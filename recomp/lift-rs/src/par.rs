// par.rs -- the parallel map the whole lift is built on.
//
// A fixed pool of scoped threads pulls indices from one counter, so work as
// uneven as a 400-instruction leaf next to a 4,000-instruction body still
// balances. Results are returned in input order: every consumer here indexes
// them by position, and the output files depend on that order.

use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::OnceLock;
use std::time::Instant;

fn start() -> &'static Instant {
    static T0: OnceLock<Instant> = OnceLock::new();
    T0.get_or_init(Instant::now)
}

/// LIFT_RS_TRACE=1 puts the per-phase timings on stderr. The stdout lines are
/// the Python's, so a diagnosis has to go somewhere else.
pub fn trace(msg: &str) {
    if std::env::var_os("LIFT_RS_TRACE").is_some() {
        eprintln!("[trace {:>8.3}s] {}", start().elapsed().as_secs_f64(), msg);
    }
}

pub fn timed<T>(label: &str, f: impl FnOnce() -> T) -> T {
    if std::env::var_os("LIFT_RS_TRACE").is_none() {
        return f();
    }
    let t = Instant::now();
    let r = f();
    eprintln!("[trace {:>8.3}s] {} took {:.3}s", start().elapsed().as_secs_f64(), label, t.elapsed().as_secs_f64());
    r
}

pub fn default_threads() -> usize {
    std::thread::available_parallelism().map(|n| n.get()).unwrap_or(1)
}

pub fn par_map<T, R, F>(items: &[T], threads: usize, f: F) -> Vec<R>
where
    T: Sync,
    R: Send,
    F: Fn(&T) -> R + Sync,
{
    let n = items.len();
    if n == 0 {
        return Vec::new();
    }
    let nthreads = threads.clamp(1, n);
    if nthreads == 1 {
        return items.iter().map(|i| f(i)).collect();
    }
    let next = AtomicUsize::new(0);
    std::thread::scope(|s| {
        let (tx, rx) = std::sync::mpsc::channel::<(usize, R)>();
        for _ in 0..nthreads {
            let tx = tx.clone();
            let next = &next;
            let f = &f;
            s.spawn(move || loop {
                let i = next.fetch_add(1, Ordering::Relaxed);
                if i >= n {
                    break;
                }
                let r = f(&items[i]);
                if tx.send((i, r)).is_err() {
                    break;
                }
            });
        }
        drop(tx);
        let mut slots: Vec<Option<R>> = Vec::with_capacity(n);
        slots.resize_with(n, || None);
        for (i, r) in rx {
            slots[i] = Some(r);
        }
        slots.into_iter().map(|x| x.unwrap()).collect()
    })
}
