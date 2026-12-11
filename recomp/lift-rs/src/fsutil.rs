// fsutil.rs -- os.path's lexical helpers, which the lift's file layout depends
// on. None of them touch the filesystem except canonicalize-style.

pub fn dirname(p: &str) -> String {
    let p = p.trim_end_matches('/');
    if p.is_empty() {
        return String::new();
    }
    match p.rfind('/') {
        None => String::new(),
        Some(0) => "/".to_string(),
        Some(i) => p[..i].to_string(),
    }
}

pub fn basename(p: &str) -> String {
    let p = p.trim_end_matches('/');
    match p.rfind('/') {
        None => p.to_string(),
        Some(i) => p[i + 1..].to_string(),
    }
}

/// os.path.normpath, lexically: "." and ".." resolved, a trailing slash
/// dropped, doubled slashes collapsed.
pub fn normpath(p: &str) -> String {
    if p.is_empty() {
        return ".".to_string();
    }
    let abs = p.starts_with('/');
    let mut parts: Vec<&str> = Vec::new();
    for seg in p.split('/') {
        match seg {
            "" | "." => {}
            ".." => {
                if let Some(last) = parts.last() {
                    if *last != ".." {
                        parts.pop();
                        continue;
                    }
                }
                if !abs {
                    parts.push("..");
                }
            }
            s => parts.push(s),
        }
    }
    let body = parts.join("/");
    if abs {
        format!("/{}", body)
    } else if body.is_empty() {
        ".".to_string()
    } else {
        body
    }
}

pub fn is_absolute(p: &str) -> bool {
    p.starts_with('/')
}

/// os.path.abspath: join with the current directory, then normpath.
pub fn abspath(p: &str) -> String {
    if is_absolute(p) {
        return normpath(p);
    }
    let cwd = std::env::current_dir()
        .map(|d| d.to_string_lossy().to_string())
        .unwrap_or_else(|_| "/".to_string());
    normpath(&format!("{}/{}", cwd, p))
}

/// os.path.join: an absolute second argument replaces the first.
pub fn join(a: &str, b: &str) -> String {
    if is_absolute(b) {
        return b.to_string();
    }
    if a.is_empty() {
        return b.to_string();
    }
    if b.is_empty() {
        return format!("{}/", a);
    }
    if a.ends_with('/') {
        format!("{}{}", a, b)
    } else {
        format!("{}/{}", a, b)
    }
}
