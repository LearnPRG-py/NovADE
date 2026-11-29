mod sim;

use std::process::Command;
use std::sync::Mutex;
use tauri::State;

#[tauri::command]
fn run_compiler(source: String) -> Result<String, String> {
    let rocket_dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../Rocket++");
    std::fs::write(rocket_dir.join("test.rpp"), source).map_err(|e| e.to_string())?;
    let output = Command::new(rocket_dir.join("test"))
        .arg("--no-sim")
        .current_dir(&rocket_dir)
        .output()
        .map_err(|e| e.to_string())?;

    let stdout = String::from_utf8_lossy(&output.stdout).to_string();
    let stderr = String::from_utf8_lossy(&output.stderr).to_string();

    if output.status.success() {
        Ok(stdout)
    } else {
        Err(format!("{}\n{}", stdout, stderr))
    }
}

#[tauri::command]
async fn run_simulation(flags: String) -> Result<(), String> {
    // The simulator can take a while, so run it off the main thread.
    tauri::async_runtime::spawn_blocking(move || {
        let rocket_dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../Rocket++");
        let output = Command::new(rocket_dir.join("test"))
            .args(flags.split_whitespace())
            .current_dir(&rocket_dir)
            .output()
            .map_err(|e| e.to_string())?;

        if output.status.success() {
            Ok(())
        } else {
            let stdout = String::from_utf8_lossy(&output.stdout);
            let stderr = String::from_utf8_lossy(&output.stderr);
            Err(format!("{}\n{}", stdout, stderr))
        }
    })
    .await
    .map_err(|e| e.to_string())?
}

// The loaded simulation, kept in memory so the CSV is only read once per load.
#[derive(Default)]
struct SimStore(Mutex<Vec<sim::SimEntry>>);

#[tauri::command]
fn load_sim(store: State<SimStore>) -> Result<(), String> {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../../Rocket++/sim_output.csv");
    let mut entries = store.0.lock().map_err(|e| e.to_string())?;
    // Drop the previous run first, so a failed load can't leave stale data.
    entries.clear();

    let text = std::fs::read_to_string(&path)
        .map_err(|e| format!("Couldn't read {}: {}", path.display(), e))?;
    *entries = sim::parse_csv(&text)?;
    Ok(())
}

#[tauri::command]
fn get_timestep(store: State<SimStore>) -> Result<f32, String> {
    let entries = store.0.lock().map_err(|e| e.to_string())?;
    match entries.as_slice() {
        [first, second, ..] => Ok(second.time - first.time),
        _ => Err("No simulation is loaded".to_string()),
    }
}

#[tauri::command]
async fn read_rpp_file() -> Result<String, String> {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../Rocket++/test.rpp");
    std::fs::read_to_string(&path)
        .map_err(|e| format!("Couldn't read {}: {}", path.display(), e))
}

#[tauri::command]
fn get_sim_end(store: State<SimStore>) -> Result<f32, String> {
    let entries = store.0.lock().map_err(|e| e.to_string())?;
    entries
        .last()
        .map(|entry| entry.time)
        .ok_or_else(|| "No simulation is loaded".to_string())
}

#[tauri::command]
fn get_sim_data(time: f32, store: State<SimStore>) -> Result<sim::SimEntry, String> {
    let entries = store.0.lock().map_err(|e| e.to_string())?;
    sim::entry_at(&entries, time)
        .cloned()
        .ok_or_else(|| "No simulation is loaded".to_string())
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_opener::init())
        .manage(SimStore::default())
        .invoke_handler(tauri::generate_handler![
            run_compiler,
            run_simulation,
            load_sim,
            get_timestep,
            get_sim_end,
            get_sim_data,
            read_rpp_file
        ])
        .run(tauri::generate_context!())
        .expect("error while running tauri application");
}
