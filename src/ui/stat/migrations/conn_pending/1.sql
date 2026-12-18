CREATE TABLE app(
  app_id INTEGER PRIMARY KEY,
  conf_app_id INTEGER,
  path TEXT NOT NULL,
  name TEXT,
  creat_time INTEGER NOT NULL
);

CREATE UNIQUE INDEX app_path_uk ON app(path);
CREATE INDEX app_conf_app_id_idx ON app(conf_app_id);

CREATE TABLE conn(
  conn_id INTEGER PRIMARY KEY AUTOINCREMENT, -- not reused: the views add the new ids only
  app_id INTEGER NOT NULL,
  conn_time INTEGER NOT NULL,
  process_id INTEGER NOT NULL,
  reason INTEGER NOT NULL,
  blocked BOOLEAN NOT NULL,
  dropped BOOLEAN NOT NULL DEFAULT 0,
  alerted BOOLEAN NOT NULL DEFAULT 0,
  terminated BOOLEAN NOT NULL DEFAULT 0,
  inherited BOOLEAN NOT NULL,
  injected BOOLEAN NOT NULL DEFAULT 0,
  proxied BOOLEAN NOT NULL DEFAULT 0,
  proxy_relay BOOLEAN NOT NULL DEFAULT 0,
  proxy_id INTEGER,
  inherit_app_id INTEGER,
  inbound BOOLEAN NOT NULL,
  loopback BOOLEAN NOT NULL DEFAULT 0,
  local_net BOOLEAN NOT NULL DEFAULT 0,
  ip_proto INTEGER NOT NULL,
  local_port INTEGER NOT NULL,
  remote_port INTEGER NOT NULL,
  local_ip INTEGER,
  remote_ip INTEGER,
  local_ip6 BLOB,
  remote_ip6 BLOB,
  remote_host TEXT,
  country INTEGER,
  zone_id INTEGER,
  rule_id INTEGER,
  flow_id INTEGER NOT NULL,
  app_asked BOOLEAN NOT NULL
);

CREATE INDEX conn_app_id_idx ON conn(app_id);
CREATE INDEX conn_inherit_app_id_idx ON conn(inherit_app_id) WHERE inherit_app_id IS NOT NULL;
