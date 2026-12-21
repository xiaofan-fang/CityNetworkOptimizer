-- 城市通信网络布线优化系统 - MySQL 8.0+ schema
-- 所有业务表显式使用 InnoDB 与 utf8mb4。重复执行会重建表并清空所有数据。
SET NAMES utf8mb4;
CREATE DATABASE IF NOT EXISTS citywire CHARACTER SET utf8mb4 COLLATE utf8mb4_0900_ai_ci;
USE citywire;
SET FOREIGN_KEY_CHECKS = 0;
DROP TABLE IF EXISTS run_edges;
DROP TABLE IF EXISTS run_components;
DROP TABLE IF EXISTS optimization_runs;
DROP TABLE IF EXISTS roads;
DROP TABLE IF EXISTS cities;
SET FOREIGN_KEY_CHECKS = 1;

CREATE TABLE cities (
  id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  code VARCHAR(16) NOT NULL,
  name VARCHAR(80) NOT NULL,
  x_coord DECIMAL(9,2) NOT NULL,
  y_coord DECIMAL(9,2) NOT NULL,
  description VARCHAR(500) NOT NULL DEFAULT '',
  created_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
  updated_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6) ON UPDATE CURRENT_TIMESTAMP(6),
  PRIMARY KEY (id),
  UNIQUE KEY uk_cities_code (code),
  UNIQUE KEY uk_cities_name (name),
  CONSTRAINT chk_cities_code CHECK (CHAR_LENGTH(code) BETWEEN 2 AND 16),
  CONSTRAINT chk_cities_name CHECK (CHAR_LENGTH(TRIM(name)) BETWEEN 1 AND 80),
  CONSTRAINT chk_cities_x CHECK (x_coord >= 0 AND x_coord <= 1000),
  CONSTRAINT chk_cities_y CHECK (y_coord >= 0 AND y_coord <= 640)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci COMMENT='城市节点';

CREATE TABLE roads (
  id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  city_a_id BIGINT UNSIGNED NOT NULL,
  city_b_id BIGINT UNSIGNED NOT NULL,
  cost DECIMAL(18,2) NOT NULL,
  note VARCHAR(255) NOT NULL DEFAULT '',
  created_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
  updated_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6) ON UPDATE CURRENT_TIMESTAMP(6),
  PRIMARY KEY (id),
  UNIQUE KEY uk_roads_city_pair (city_a_id, city_b_id),
  KEY idx_roads_city_b (city_b_id),
  CONSTRAINT fk_roads_city_a FOREIGN KEY (city_a_id) REFERENCES cities(id) ON DELETE CASCADE ON UPDATE RESTRICT,
  CONSTRAINT fk_roads_city_b FOREIGN KEY (city_b_id) REFERENCES cities(id) ON DELETE CASCADE ON UPDATE RESTRICT,
  CONSTRAINT chk_roads_city_order CHECK (city_a_id < city_b_id),
  CONSTRAINT chk_roads_cost CHECK (cost > 0 AND cost <= 999999999999.99)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci COMMENT='无向道路（端点按城市ID升序规范化）';

CREATE TABLE optimization_runs (
  id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  algorithm ENUM('kruskal','prim') NOT NULL,
  start_city_id BIGINT UNSIGNED NULL,
  start_city_name VARCHAR(80) NULL,
  city_count INT UNSIGNED NOT NULL,
  road_count INT UNSIGNED NOT NULL,
  connected TINYINT(1) NOT NULL,
  component_count INT UNSIGNED NOT NULL,
  selected_count INT UNSIGNED NOT NULL,
  total_cost DECIMAL(18,2) NOT NULL,
  elapsed_ns BIGINT UNSIGNED NOT NULL,
  operation_count BIGINT UNSIGNED NOT NULL,
  comparison_count BIGINT UNSIGNED NOT NULL,
  graph_fingerprint CHAR(16) NOT NULL,
  message VARCHAR(400) NOT NULL,
  result_json JSON NOT NULL,
  created_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
  PRIMARY KEY (id),
  KEY idx_runs_created_at (created_at),
  KEY idx_runs_algorithm_created (algorithm, created_at),
  KEY idx_runs_fingerprint (graph_fingerprint),
  KEY idx_runs_start_city (start_city_id),
  CONSTRAINT fk_runs_start_city FOREIGN KEY (start_city_id) REFERENCES cities(id) ON DELETE SET NULL ON UPDATE RESTRICT,
  CONSTRAINT chk_runs_counts CHECK (component_count >= 0 AND selected_count >= 0),
  CONSTRAINT chk_runs_cost CHECK (total_cost >= 0)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci COMMENT='每次优化运行及完整结果快照';

CREATE TABLE run_components (
  run_id BIGINT UNSIGNED NOT NULL,
  component_no INT UNSIGNED NOT NULL,
  city_count INT UNSIGNED NOT NULL,
  edge_count INT UNSIGNED NOT NULL,
  total_cost DECIMAL(18,2) NOT NULL,
  PRIMARY KEY (run_id, component_no),
  CONSTRAINT fk_run_components_run FOREIGN KEY (run_id) REFERENCES optimization_runs(id) ON DELETE CASCADE ON UPDATE RESTRICT,
  CONSTRAINT chk_run_components_no CHECK (component_no >= 1),
  CONSTRAINT chk_run_components_cost CHECK (total_cost >= 0)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci COMMENT='运行结果各连通分量汇总';

CREATE TABLE run_edges (
  id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  run_id BIGINT UNSIGNED NOT NULL,
  component_no INT UNSIGNED NOT NULL,
  selection_order INT UNSIGNED NOT NULL,
  edge_index INT UNSIGNED NOT NULL,
  road_id_snapshot BIGINT UNSIGNED NULL,
  u_city_id_snapshot BIGINT UNSIGNED NOT NULL,
  v_city_id_snapshot BIGINT UNSIGNED NOT NULL,
  u_code VARCHAR(16) NOT NULL,
  u_name VARCHAR(80) NOT NULL,
  v_code VARCHAR(16) NOT NULL,
  v_name VARCHAR(80) NOT NULL,
  cost DECIMAL(18,2) NOT NULL,
  created_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
  PRIMARY KEY (id),
  UNIQUE KEY uk_run_edges_order (run_id, selection_order),
  KEY idx_run_edges_run_component (run_id, component_no),
  CONSTRAINT fk_run_edges_run FOREIGN KEY (run_id) REFERENCES optimization_runs(id) ON DELETE CASCADE ON UPDATE RESTRICT,
  CONSTRAINT chk_run_edges_order CHECK (selection_order >= 1),
  CONSTRAINT chk_run_edges_component CHECK (component_no >= 1),
  CONSTRAINT chk_run_edges_cost CHECK (cost > 0)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci COMMENT='选中边快照（不依赖可能被修改或删除的道路外键）';
