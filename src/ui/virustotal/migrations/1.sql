CREATE TABLE report(
  content_hash BLOB PRIMARY KEY,
  status INTEGER NOT NULL,
  malicious_count INTEGER NOT NULL,
  suspicious_count INTEGER NOT NULL,
  total_count INTEGER NOT NULL,
  analysis_time INTEGER NOT NULL,
  check_time INTEGER NOT NULL,
  expire_time INTEGER NOT NULL
) WITHOUT ROWID;
