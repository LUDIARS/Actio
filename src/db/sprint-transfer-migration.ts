// Retain the exact IDs and the original team after a transfer, including after reversal.
export const sprintTransferDdl = `CREATE TABLE IF NOT EXISTS sprint_transfers (
  id TEXT PRIMARY KEY, from_team_id TEXT NOT NULL, to_team_id TEXT NOT NULL,
  actor_id TEXT NOT NULL, moved_ids_json TEXT NOT NULL, created_at TEXT NOT NULL,
  reverses_id TEXT UNIQUE REFERENCES sprint_transfers(id)
)`;
