CREATE TABLE app(
  app_id INTEGER PRIMARY KEY,
  path TEXT NOT NULL,
  alt_path TEXT,
  file_descr TEXT,
  company_name TEXT,
  product_name TEXT,
  product_ver TEXT,
  sign_status INTEGER,
  sign_check_time INTEGER,
  signer TEXT,
  signer_name TEXT,
  signer_subject TEXT,
  signer_root BLOB,
  file_hash BLOB,
  content_hash BLOB,
  file_mod_time INTEGER,
  file_size INTEGER,
  file_volume INTEGER,
  file_id INTEGER,
  file_usn INTEGER,
  icon_id INTEGER
);

CREATE UNIQUE INDEX app_path_uk ON app(path);

CREATE TABLE icon(
  icon_id INTEGER PRIMARY KEY,
  ref_count INTEGER NOT NULL,
  hash INTEGER NOT NULL,
  image BLOB NOT NULL
);

CREATE INDEX icon_hash_idx ON icon(hash);
