CREATE TABLE app(
  app_id INTEGER PRIMARY KEY,
  conf_app_id INTEGER,
  path TEXT NOT NULL,
  traf_time INTEGER NOT NULL -- the last hour of its connections' writes
);

CREATE UNIQUE INDEX app_path_uk ON app(path);

-- The allowed connections with their total traffic
CREATE TABLE conn(
  conn_id INTEGER PRIMARY KEY,
  app_id INTEGER NOT NULL,
  conn_time INTEGER NOT NULL,
  process_id INTEGER NOT NULL,
  reason INTEGER NOT NULL,
  terminated BOOLEAN NOT NULL,
  inherited BOOLEAN NOT NULL,
  injected BOOLEAN NOT NULL,
  proxy_relay BOOLEAN NOT NULL, -- to the proxy: by its original remote
  proxy_id INTEGER,
  inherit_app_id INTEGER,
  inbound BOOLEAN NOT NULL,
  local_net BOOLEAN NOT NULL,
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
  --
  end_time INTEGER NOT NULL, -- of the last traffic, while opened
  in_bytes INTEGER NOT NULL,
  out_bytes INTEGER NOT NULL
);

CREATE INDEX conn_app_id_idx ON conn(app_id);
CREATE INDEX conn_inherit_app_id_idx ON conn(inherit_app_id) WHERE inherit_app_id IS NOT NULL;
CREATE INDEX conn_time_idx ON conn(conn_time);

-- The opened connections: continued by their flows after the service's restart
CREATE TABLE conn_flow(
  conn_id INTEGER PRIMARY KEY,
  flow_id INTEGER NOT NULL
) WITHOUT ROWID;

CREATE TABLE host(
  host_id INTEGER PRIMARY KEY,
  name TEXT NOT NULL, -- the remote host's name, else its address
  traf_time INTEGER NOT NULL -- the last hour in traffic_host_hour
);

CREATE UNIQUE INDEX host_name_uk ON host(name);

-- The connections' traffic by hours: kept longer than the connections
CREATE TABLE traffic_host_hour(
  traf_time INTEGER NOT NULL,
  app_id INTEGER NOT NULL,
  host_id INTEGER NOT NULL, -- 0: the other hosts, over the limit of a program's ones
  port INTEGER NOT NULL, -- the remote one of an outbound connection, the local one of an inbound
  ip_proto INTEGER NOT NULL,
  inbound BOOLEAN NOT NULL,
  in_bytes INTEGER NOT NULL,
  out_bytes INTEGER NOT NULL,
  PRIMARY KEY (traf_time, app_id, host_id, port, ip_proto, inbound)
) WITHOUT ROWID;
