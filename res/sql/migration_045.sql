UPDATE modes SET submodes = '["PCW"]' WHERE name = 'CW';
UPDATE modes SET submodes = '["ISCAT-A", "ISCAT-B"]' WHERE name = 'ISCAT';
UPDATE modes SET submodes = '["JT9-1", "JT9-2", "JT9-5", "JT9-10", "JT9-30", "JT9A", "JT9B", "JT9C", "JT9D", "JT9E", "JT9E FAST", "JT9F", "JT9F FAST", "JT9G", "JT9G FAST", "JT9H", "JT9H FAST"]' WHERE name = 'JT9';
UPDATE modes SET submodes = '["ASCI"]' WHERE name = 'RTTY';
UPDATE modes SET submodes = '["AMTORFEC", "GTOR", "NAVTEX", "SITORB"]' WHERE name = 'TOR';
UPDATE modes SET name = 'PSK2K' WHERE name = 'PSK2';

ALTER TABLE rig_profiles ADD cw_ptt_timing_enabled INTEGER NOT NULL DEFAULT 0;
ALTER TABLE rig_profiles ADD cw_ptt_lead_in_ms INTEGER DEFAULT NULL;
ALTER TABLE rig_profiles ADD cw_ptt_tail_ms INTEGER DEFAULT NULL;
