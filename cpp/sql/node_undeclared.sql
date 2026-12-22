-- Node の起動時 migration が作らない表のうち、C++ 版が使うもの。スキーマの宣言 (src/db) から作った。
-- 2 回流しても同じ結果になる。既にある表の列は変えない。先に check_schema.sql で足りない表を確かめる。
-- 作り直し: node scripts/cpp-parity/run.mjs --write-schema
BEGIN;
CREATE TABLE IF NOT EXISTS "app_settings" (
	"key" text PRIMARY KEY NOT NULL,
	"value" text NOT NULL,
	"updated_at" timestamp NOT NULL
);
CREATE TABLE IF NOT EXISTS "my_plans" (
	"id" text PRIMARY KEY NOT NULL,
	"user_id" text NOT NULL,
	"group_id" text,
	"name" text NOT NULL,
	"pattern_type" text DEFAULT 'basic' NOT NULL,
	"valid_from" text,
	"valid_until" text,
	"weekly_schedule" jsonb DEFAULT '{}'::jsonb NOT NULL,
	"is_active" boolean DEFAULT true NOT NULL,
	"priority" integer DEFAULT 0 NOT NULL,
	"created_at" timestamp NOT NULL,
	"updated_at" timestamp NOT NULL
);
CREATE TABLE IF NOT EXISTS "notification_preferences" (
	"id" text PRIMARY KEY NOT NULL,
	"user_id" text NOT NULL,
	"channel" text NOT NULL,
	"enabled_events" jsonb DEFAULT '[]'::jsonb NOT NULL,
	"reminder_day_before" boolean DEFAULT true NOT NULL,
	"reminder_day_before_time" text DEFAULT '18:00' NOT NULL,
	"reminder_morning_of" boolean DEFAULT true NOT NULL,
	"reminder_morning_of_time" text DEFAULT '08:00' NOT NULL,
	"reminder_before" boolean DEFAULT true NOT NULL,
	"reminder_before_minutes" integer DEFAULT 15 NOT NULL,
	"quiet_hours_start" text DEFAULT '22:00' NOT NULL,
	"quiet_hours_end" text DEFAULT '07:00' NOT NULL,
	CONSTRAINT "unique_user_channel" UNIQUE("user_id","channel")
);
CREATE TABLE IF NOT EXISTS "notifications" (
	"id" text PRIMARY KEY NOT NULL,
	"user_id" text NOT NULL,
	"event" text NOT NULL,
	"channel" text NOT NULL,
	"title" text NOT NULL,
	"body" text NOT NULL,
	"is_read" boolean DEFAULT false NOT NULL,
	"created_at" timestamp NOT NULL
);
CREATE TABLE IF NOT EXISTS "personal_events" (
	"id" text PRIMARY KEY NOT NULL,
	"user_id" text NOT NULL,
	"title" text NOT NULL,
	"description" text,
	"day" integer NOT NULL,
	"period" integer NOT NULL,
	"duration" integer DEFAULT 1 NOT NULL,
	"start_time" text,
	"end_time" text,
	"event_type" text DEFAULT 'personal' NOT NULL,
	"plan_id" text,
	"is_private" boolean DEFAULT true NOT NULL,
	"created_at" timestamp NOT NULL,
	"updated_at" timestamp NOT NULL,
	CONSTRAINT "unique_personal_slot" UNIQUE("user_id","day","period")
);
CREATE TABLE IF NOT EXISTS "plans" (
	"id" text PRIMARY KEY NOT NULL,
	"user_id" text NOT NULL,
	"name" text NOT NULL,
	"description" text,
	"days" jsonb DEFAULT '[]'::jsonb NOT NULL,
	"start_period" integer NOT NULL,
	"duration" integer DEFAULT 1 NOT NULL,
	"event_type" text DEFAULT 'personal' NOT NULL,
	"is_private" boolean DEFAULT true NOT NULL,
	"is_active" boolean DEFAULT true NOT NULL,
	"created_at" timestamp NOT NULL,
	"updated_at" timestamp NOT NULL
);
CREATE TABLE IF NOT EXISTS "webhook_delivery_logs" (
	"id" text PRIMARY KEY NOT NULL,
	"webhook_id" text NOT NULL,
	"delivery_id" text NOT NULL,
	"event" text NOT NULL,
	"status_code" integer,
	"success" boolean NOT NULL,
	"retry_count" integer DEFAULT 0 NOT NULL,
	"latency_ms" integer DEFAULT 0 NOT NULL,
	"created_at" timestamp NOT NULL
);
CREATE TABLE IF NOT EXISTS "webhook_endpoints" (
	"id" text PRIMARY KEY NOT NULL,
	"url" text NOT NULL,
	"events" jsonb DEFAULT '[]'::jsonb NOT NULL,
	"secret" text NOT NULL,
	"is_active" boolean DEFAULT true NOT NULL,
	"created_by" text NOT NULL,
	"fail_count" integer DEFAULT 0 NOT NULL,
	"last_delivered_at" timestamp,
	"created_at" timestamp NOT NULL
);
DO $$ BEGIN
  IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'my_plans_user_id_users_id_fk') THEN
    ALTER TABLE "my_plans" ADD CONSTRAINT "my_plans_user_id_users_id_fk" FOREIGN KEY ("user_id") REFERENCES "public"."users"("id") ON DELETE no action ON UPDATE no action;
  END IF;
END $$;
DO $$ BEGIN
  IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'personal_events_user_id_users_id_fk') THEN
    ALTER TABLE "personal_events" ADD CONSTRAINT "personal_events_user_id_users_id_fk" FOREIGN KEY ("user_id") REFERENCES "public"."users"("id") ON DELETE no action ON UPDATE no action;
  END IF;
END $$;
DO $$ BEGIN
  IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'plans_user_id_users_id_fk') THEN
    ALTER TABLE "plans" ADD CONSTRAINT "plans_user_id_users_id_fk" FOREIGN KEY ("user_id") REFERENCES "public"."users"("id") ON DELETE no action ON UPDATE no action;
  END IF;
END $$;
DO $$ BEGIN
  IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'webhook_delivery_logs_webhook_id_webhook_endpoints_id_fk') THEN
    ALTER TABLE "webhook_delivery_logs" ADD CONSTRAINT "webhook_delivery_logs_webhook_id_webhook_endpoints_id_fk" FOREIGN KEY ("webhook_id") REFERENCES "public"."webhook_endpoints"("id") ON DELETE no action ON UPDATE no action;
  END IF;
END $$;
CREATE INDEX IF NOT EXISTS "idx_myplan_user" ON "my_plans" USING btree ("user_id");
CREATE INDEX IF NOT EXISTS "idx_myplan_group" ON "my_plans" USING btree ("group_id");
CREATE INDEX IF NOT EXISTS "idx_notification_user" ON "notifications" USING btree ("user_id");
CREATE INDEX IF NOT EXISTS "idx_personal_event_user" ON "personal_events" USING btree ("user_id");
CREATE INDEX IF NOT EXISTS "idx_personal_event_plan" ON "personal_events" USING btree ("plan_id");
CREATE INDEX IF NOT EXISTS "idx_plan_user" ON "plans" USING btree ("user_id");
CREATE INDEX IF NOT EXISTS "idx_delivery_webhook" ON "webhook_delivery_logs" USING btree ("webhook_id");
COMMIT;
