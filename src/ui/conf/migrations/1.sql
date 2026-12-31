CREATE TABLE zone(
  zone_id INTEGER PRIMARY KEY,
  enabled BOOLEAN NOT NULL,
  custom_url BOOLEAN NOT NULL,
  name TEXT NOT NULL,
  source_code TEXT NOT NULL,
  url TEXT,
  form_data TEXT,
  json_filter TEXT,
  address_count INTEGER,
  text_inline TEXT,
  text_checksum TEXT,
  bin_checksum TEXT,
  source_modtime INTEGER,
  last_run INTEGER,
  last_success INTEGER,
  mod_time INTEGER
);

CREATE TABLE address_group(
  addr_group_id INTEGER PRIMARY KEY,
  include_all BOOLEAN NOT NULL,
  exclude_all BOOLEAN NOT NULL,
  include_zones INTEGER NOT NULL DEFAULT 0, -- zone ids bit mask
  exclude_zones INTEGER NOT NULL DEFAULT 0, -- zone ids bit mask
  include_text TEXT NOT NULL,
  exclude_text TEXT NOT NULL
);

CREATE TABLE time_period(
  period_id INTEGER PRIMARY KEY,
  enabled BOOLEAN NOT NULL DEFAULT 1,
  name TEXT NOT NULL,
  notes TEXT,
  mod_time INTEGER NOT NULL
);

CREATE TABLE time_period_interval(
  interval_id INTEGER PRIMARY KEY,
  period_id INTEGER NOT NULL,
  order_index INTEGER NOT NULL,
  week_days INTEGER NOT NULL, -- Monday = 1 << 0, ..., Sunday = 1 << 6
  time_from TEXT NOT NULL, -- "hh:mm"
  time_to TEXT NOT NULL -- "hh:mm"
);

CREATE INDEX time_period_interval_period_id_idx ON time_period_interval(period_id);

CREATE TABLE app_group(
  group_id INTEGER PRIMARY KEY,
  enabled BOOLEAN NOT NULL,
  exclusive BOOLEAN NOT NULL DEFAULT 0,
  period_enabled BOOLEAN NOT NULL DEFAULT 1,
  name TEXT NOT NULL,
  notes TEXT,
  period_id INTEGER,
  rule_id INTEGER,
  mod_time INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE speed_limit(
  limit_id INTEGER PRIMARY KEY,
  enabled BOOLEAN NOT NULL,
  inbound BOOLEAN NOT NULL,
  period_enabled BOOLEAN NOT NULL DEFAULT 1,
  name TEXT NOT NULL,
  notes TEXT,
  period_id INTEGER,
  packet_loss INTEGER NOT NULL DEFAULT 0, -- in 1/100 percent
  latency INTEGER NOT NULL DEFAULT 0, -- milliseconds
  kbps INTEGER NOT NULL, -- kilobits per second
  bufsize INTEGER NOT NULL DEFAULT 150000, -- bytes
  mod_time INTEGER NOT NULL
);

CREATE TABLE bind(
  bind_id INTEGER PRIMARY KEY,
  bind_udp BOOLEAN NOT NULL DEFAULT 1,
  name TEXT NOT NULL,
  adapter_guid TEXT NOT NULL,
  mod_time INTEGER NOT NULL
);

CREATE TABLE proxy(
  proxy_id INTEGER PRIMARY KEY,
  proxy_type INTEGER NOT NULL DEFAULT 0, -- 0: SOCKS5, 1: HTTP
  proxy_locals BOOLEAN NOT NULL DEFAULT 0,
  filter_localhost BOOLEAN NOT NULL DEFAULT 0,
  proxy_ipv6 BOOLEAN NOT NULL DEFAULT 1,
  proxy_udp BOOLEAN NOT NULL DEFAULT 1,
  proxy_dns BOOLEAN NOT NULL DEFAULT 0,
  accept_zones INTEGER NOT NULL DEFAULT 0, -- zone ids bit mask: proxy only to them
  reject_zones INTEGER NOT NULL DEFAULT 0, -- zone ids bit mask: don't proxy to them
  name TEXT NOT NULL,
  notes TEXT,
  host TEXT NOT NULL,
  port INTEGER NOT NULL,
  user_name TEXT,
  password TEXT,
  mod_time INTEGER NOT NULL
);

CREATE TABLE scenario(
  scenario_id INTEGER PRIMARY KEY, -- 1: the default one
  proxy_all BOOLEAN NOT NULL DEFAULT 0,
  proxy_id INTEGER, -- the Default Proxy
  groups_on_mask INTEGER NOT NULL DEFAULT 0, -- enabled group ids bit mask
  name TEXT NOT NULL,
  notes TEXT,
  flags TEXT NOT NULL DEFAULT '{}', -- JSON
  mod_time INTEGER NOT NULL
);

-- The active scenario's values are saved on the switch to another one
INSERT INTO scenario(scenario_id, name, mod_time) VALUES(1, '', 0);

CREATE TABLE publisher(
  publisher_id INTEGER PRIMARY KEY AUTOINCREMENT, -- UINT16, not reused: the processes refer to the ids
  signer TEXT NOT NULL, -- the signing certificate's subject: CN, O, C
  name TEXT NOT NULL,
  subject TEXT, -- the full subject, for display
  roots TEXT NOT NULL -- the allowed chain roots' SHA-1 thumbprints: upper hex, comma-separated
);

CREATE UNIQUE INDEX publisher_signer_uk ON publisher(signer);

CREATE TABLE trusted_publisher(
  publisher_id INTEGER PRIMARY KEY, -- all the publisher's files are allowed
  enabled BOOLEAN NOT NULL DEFAULT 1
);

CREATE TABLE app(
  app_id INTEGER PRIMARY KEY AUTOINCREMENT, -- not reused: the driver's log refers to the ids
  origin_path TEXT,
  path TEXT,
  icon_path TEXT,
  name TEXT,
  notes TEXT,
  is_wildcard BOOLEAN NOT NULL DEFAULT 0,
  apply_parent BOOLEAN NOT NULL DEFAULT 0,
  apply_child BOOLEAN NOT NULL DEFAULT 0,
  apply_spec_child BOOLEAN NOT NULL DEFAULT 0,
  kill_child BOOLEAN NOT NULL DEFAULT 0,
  block_inbound BOOLEAN NOT NULL DEFAULT 0,
  block_outbound BOOLEAN NOT NULL DEFAULT 0,
  block_inet BOOLEAN NOT NULL DEFAULT 0,
  block_lan BOOLEAN NOT NULL DEFAULT 0,
  parked BOOLEAN NOT NULL DEFAULT 0,
  log_stat BOOLEAN NOT NULL DEFAULT 1,
  log_allowed_conn BOOLEAN NOT NULL DEFAULT 1,
  log_blocked_conn BOOLEAN NOT NULL DEFAULT 1,
  blocked BOOLEAN NOT NULL,
  ask BOOLEAN NOT NULL DEFAULT 0,
  kill_process BOOLEAN NOT NULL DEFAULT 0,
  groups_mask INTEGER NOT NULL DEFAULT 0, -- group ids bit mask
  in_limit_enabled BOOLEAN NOT NULL DEFAULT 1,
  out_limit_enabled BOOLEAN NOT NULL DEFAULT 1,
  in_limit_id INTEGER,
  out_limit_id INTEGER,
  proxy_id INTEGER,
  bind_id INTEGER,
  accept_zones INTEGER NOT NULL DEFAULT 0, -- zone ids bit mask
  reject_zones INTEGER NOT NULL DEFAULT 0, -- zone ids bit mask
  filters_text TEXT,
  publisher_id INTEGER, -- the file must be signed by the publisher
  trust_publisher BOOLEAN NOT NULL DEFAULT 0, -- asked, unless its publisher is trusted
  check_file_changes BOOLEAN NOT NULL DEFAULT 1, -- compare the files with their snapshots
  creat_time INTEGER NOT NULL,
  end_action INTEGER NOT NULL DEFAULT 0,
  end_time INTEGER
);

CREATE UNIQUE INDEX app_path_uk ON app(path);
CREATE INDEX app_name_idx ON app(lower(name));
CREATE INDEX app_in_limit_id_idx ON app(in_limit_id);
CREATE INDEX app_out_limit_id_idx ON app(out_limit_id);
CREATE INDEX app_proxy_id_idx ON app(proxy_id);
CREATE INDEX app_bind_id_idx ON app(bind_id);
CREATE INDEX app_publisher_id_idx ON app(publisher_id);
CREATE INDEX app_end_time_idx ON app(end_time);

CREATE TABLE app_alert(
  app_id INTEGER PRIMARY KEY,
  file_path TEXT
);

CREATE TABLE app_file(
  app_file_id INTEGER PRIMARY KEY,
  app_id INTEGER NOT NULL,
  path TEXT NOT NULL, -- the Program's file: its path or a file under its mask
  file_version TEXT, -- the snapshot of the file accepted by the user
  file_signer TEXT, -- the signing certificate's subject: CN, O, C
  signer_root TEXT, -- the SHA-1 thumbprint of the signer's chain's root: upper hex
  signer_subject TEXT, -- the full subject, for display
  sign_status INTEGER NOT NULL DEFAULT 0,
  file_hash BLOB, -- Authenticode digest
  accept_time INTEGER NOT NULL,
  prev_version TEXT, -- the previous snapshot's one, replaced by the same publisher's update
  update_time INTEGER
);

CREATE UNIQUE INDEX app_file_app_id_path_uk ON app_file(app_id, path);

CREATE TABLE app_rule(
  app_rule_id INTEGER PRIMARY KEY,
  app_id INTEGER NOT NULL,
  rule_id INTEGER NOT NULL,
  order_index INTEGER NOT NULL
);

CREATE INDEX app_rule_app_id_idx ON app_rule(app_id);
CREATE INDEX app_rule_rule_id_idx ON app_rule(rule_id);

CREATE TABLE rule(
  rule_id INTEGER PRIMARY KEY,
  enabled BOOLEAN NOT NULL,
  blocked BOOLEAN NOT NULL,
  ask BOOLEAN NOT NULL DEFAULT 0,
  exclusive BOOLEAN NOT NULL,
  inline_zones BOOLEAN NOT NULL DEFAULT 0,
  terminate BOOLEAN NOT NULL DEFAULT 0,
  term_blocked BOOLEAN NOT NULL DEFAULT 1,
  term_drop BOOLEAN NOT NULL DEFAULT 0,
  term_ask BOOLEAN NOT NULL DEFAULT 0,
  term_alert BOOLEAN NOT NULL DEFAULT 0,
  log_allowed_conn BOOLEAN NOT NULL DEFAULT 1,
  log_blocked_conn BOOLEAN NOT NULL DEFAULT 1,
  period_enabled BOOLEAN NOT NULL DEFAULT 1,
  name TEXT NOT NULL,
  notes TEXT,
  rule_text TEXT NOT NULL,
  rule_type INTEGER NOT NULL, -- app rules, global before/after apps, preset rules
  preset_code TEXT, -- default Preset Rule's code
  period_id INTEGER,
  accept_zones INTEGER NOT NULL DEFAULT 0, -- zone ids bit mask
  reject_zones INTEGER NOT NULL DEFAULT 0, -- zone ids bit mask
  mod_time INTEGER NOT NULL
);

CREATE INDEX rule_rule_type_name_idx ON rule(rule_type, lower(name));
CREATE UNIQUE INDEX rule_preset_code_uk ON rule(preset_code);

CREATE TABLE rule_filter(
  filter_id INTEGER PRIMARY KEY,
  rule_id INTEGER NOT NULL,
  order_index INTEGER NOT NULL,
  enabled BOOLEAN NOT NULL,
  blocked BOOLEAN NOT NULL,
  name TEXT NOT NULL,
  notes TEXT,
  filter_text TEXT NOT NULL
);

CREATE INDEX rule_filter_rule_id_idx ON rule_filter(rule_id);

CREATE TABLE rule_menu(
  rule_id INTEGER PRIMARY KEY
);

CREATE TABLE rule_set(
  rule_set_id INTEGER PRIMARY KEY,
  rule_id INTEGER NOT NULL,
  sub_rule_id INTEGER NOT NULL,
  order_index INTEGER NOT NULL
);

CREATE INDEX rule_set_rule_id_idx ON rule_set(rule_id);
CREATE INDEX rule_set_sub_rule_id_idx ON rule_set(sub_rule_id);

CREATE TABLE task(
  task_id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  enabled BOOLEAN NOT NULL,
  run_on_startup BOOLEAN NOT NULL DEFAULT 0,
  delay_startup BOOLEAN NOT NULL DEFAULT 0,
  max_retries INTEGER NOT NULL DEFAULT 0,
  retry_seconds INTEGER NOT NULL DEFAULT 0,
  interval_minutes INTEGER NOT NULL DEFAULT 1440,
  last_run INTEGER NOT NULL,
  last_success INTEGER NOT NULL,
  data BLOB
);
