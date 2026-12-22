-- Node の起動時 migration が作らない通知系の表。src/db/dialects/postgres.ts の宣言を drizzle-kit export で出したもの。
-- 照合用の DB にだけ使う。本番のスキーマは C++ からも、このファイルからも作らない。
CREATE TABLE IF NOT EXISTS webhook_endpoints (
    id text PRIMARY KEY NOT NULL,
    url text NOT NULL,
    events jsonb DEFAULT '[]'::jsonb NOT NULL,
    secret text NOT NULL,
    is_active boolean DEFAULT true NOT NULL,
    created_by text NOT NULL,
    fail_count integer DEFAULT 0 NOT NULL,
    last_delivered_at timestamp,
    created_at timestamp NOT NULL
);
CREATE TABLE IF NOT EXISTS webhook_delivery_logs (
    id text PRIMARY KEY NOT NULL,
    webhook_id text NOT NULL REFERENCES webhook_endpoints(id),
    delivery_id text NOT NULL,
    event text NOT NULL,
    status_code integer,
    success boolean NOT NULL,
    retry_count integer DEFAULT 0 NOT NULL,
    latency_ms integer DEFAULT 0 NOT NULL,
    created_at timestamp NOT NULL
);
CREATE TABLE IF NOT EXISTS notifications (
    id text PRIMARY KEY NOT NULL,
    user_id text NOT NULL,
    event text NOT NULL,
    channel text NOT NULL,
    title text NOT NULL,
    body text NOT NULL,
    is_read boolean DEFAULT false NOT NULL,
    created_at timestamp NOT NULL
);
CREATE TABLE IF NOT EXISTS notification_preferences (
    id text PRIMARY KEY NOT NULL,
    user_id text NOT NULL,
    channel text NOT NULL,
    enabled_events jsonb DEFAULT '[]'::jsonb NOT NULL,
    reminder_day_before boolean DEFAULT true NOT NULL,
    reminder_day_before_time text DEFAULT '18:00' NOT NULL,
    reminder_morning_of boolean DEFAULT true NOT NULL,
    reminder_morning_of_time text DEFAULT '08:00' NOT NULL,
    reminder_before boolean DEFAULT true NOT NULL,
    reminder_before_minutes integer DEFAULT 15 NOT NULL,
    quiet_hours_start text DEFAULT '22:00' NOT NULL,
    quiet_hours_end text DEFAULT '07:00' NOT NULL,
    CONSTRAINT unique_user_channel UNIQUE(user_id,channel)
);
