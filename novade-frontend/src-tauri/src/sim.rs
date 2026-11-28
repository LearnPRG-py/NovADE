#[derive(Clone, serde::Serialize)]
pub struct SimEntry {
    pub time: f32,
    pub position: [f32; 3],     // x, y, z
    pub velocity: [f32; 3],     // x, y, z
    pub acceleration: [f32; 3], // x, y, z
    pub control: [f32; 3],      // x, y, roll
    pub orientation: [f32; 4],  // w, x, y, z
    pub angular_velocity: [f32; 3],
}

// Columns are looked up by name, so their order in the file doesn't matter.
const COLUMNS: [&str; 20] = [
    "time", "pos_x", "pos_y", "pos_z", "vel_x", "vel_y", "vel_z", "acc_x", "acc_y", "acc_z",
    "ctrl_x", "ctrl_y", "ctrl_roll", "orient_w", "orient_x", "orient_y", "orient_z",
    "ang_vel_x", "ang_vel_y", "ang_vel_z",
];

pub fn parse_csv(text: &str) -> Result<Vec<SimEntry>, String> {
    let mut lines = text.lines();
    let header: Vec<&str> = lines
        .next()
        .ok_or("The simulation CSV is empty")?
        .split(',')
        .collect();

    let mut indices = [0; COLUMNS.len()];
    for (slot, name) in indices.iter_mut().zip(COLUMNS) {
        *slot = header
            .iter()
            .position(|column| column.trim() == name)
            .ok_or_else(|| format!("The simulation CSV has no '{}' column", name))?;
    }

    let mut entries: Vec<SimEntry> = Vec::new();
    for (row, line) in lines.enumerate() {
        let line_number = row + 2; // The header is line 1.
        let fields: Vec<&str> = line.split(',').collect();
        let mut v = [0.0_f32; COLUMNS.len()];
        for (i, &index) in indices.iter().enumerate() {
            // nan and inf mean the simulation blew up, so reject them too.
            v[i] = fields
                .get(index)
                .and_then(|field| field.trim().parse::<f32>().ok())
                .filter(|value| value.is_finite())
                .ok_or_else(|| {
                    format!("Bad '{}' value on CSV line {}", COLUMNS[i], line_number)
                })?;
        }

        if entries.last().is_some_and(|last| v[0] <= last.time) {
            return Err(format!("Time doesn't increase on CSV line {}", line_number));
        }

        entries.push(SimEntry {
            time: v[0],
            position: [v[1], v[2], v[3]],
            velocity: [v[4], v[5], v[6]],
            acceleration: [v[7], v[8], v[9]],
            control: [v[10], v[11], v[12]],
            orientation: [v[13], v[14], v[15], v[16]],
            angular_velocity: [v[17], v[18], v[19]],
        });
    }

    // Two rows are the minimum needed to know the time step.
    if entries.len() < 2 {
        return Err("The simulation CSV needs at least two rows".to_string());
    }
    Ok(entries)
}

pub fn entry_at(entries: &[SimEntry], time: f32) -> Option<&SimEntry> {
    // Index of the first row with time > request.
    let after = entries.partition_point(|entry| entry.time <= time);
    entries.get(after.saturating_sub(1))
}
