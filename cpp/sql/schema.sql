-- Actio の表の全体。空の DB に actio_admin db-apply が流す。すでに表がある DB には流さない。
-- Node 版の起動時の変更と宣言から作った DB と同じになる。ここを直しても既存の DB は変わらないので、変更は migrations/ に足す。
-- 作り直し: node scripts/cpp-parity/run.mjs --write-schema
CREATE FUNCTION public.pf_implementation_task_changed() RETURNS trigger
    LANGUAGE plpgsql
    AS $$
   BEGIN IF TG_OP = 'UPDATE' AND ROW(OLD.status, OLD.title, OLD.description, OLD.requirements, OLD.team_id)
     IS NOT DISTINCT FROM ROW(NEW.status, NEW.title, NEW.description, NEW.requirements, NEW.team_id) THEN RETURN OLD; END IF;
   IF EXISTS (SELECT 1 FROM pf_implementation_links WHERE task_id = OLD.id) THEN
     INSERT INTO pf_implementation_task_versions(task_id, revision) VALUES (OLD.id, 1)
     ON CONFLICT(task_id) DO UPDATE SET revision = pf_implementation_task_versions.revision + 1;
   END IF; RETURN OLD; END $$;

CREATE TABLE public.api_clients (
    id text NOT NULL,
    user_id text NOT NULL,
    client_id text NOT NULL,
    client_secret_hash text NOT NULL,
    name text NOT NULL,
    scopes jsonb DEFAULT '["calendar", "reminders", "schedules"]'::jsonb NOT NULL,
    is_active boolean DEFAULT true NOT NULL,
    last_used_at timestamp without time zone,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.app_settings (
    key text NOT NULL,
    value text NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.autonomous_sprint_events (
    run_id text NOT NULL,
    revision integer NOT NULL,
    team_id text NOT NULL,
    sprint_id text NOT NULL,
    action text NOT NULL,
    actor_id text NOT NULL,
    reason text NOT NULL,
    state_json text NOT NULL,
    created_at text NOT NULL
);

CREATE TABLE public.autonomous_sprint_runs (
    id text NOT NULL,
    team_id text NOT NULL,
    sprint_id text NOT NULL,
    client_id text NOT NULL,
    status text NOT NULL,
    revision integer NOT NULL,
    cycle integer NOT NULL,
    stalled_after_minutes integer NOT NULL,
    next_sprint_id text,
    claim_id text,
    task_id text,
    claimed_at text,
    warning text,
    CONSTRAINT autonomous_sprint_runs_status_check CHECK ((status = ANY (ARRAY['running'::text, 'paused'::text])))
);

CREATE TABLE public.backlog_groups (
    id text NOT NULL,
    team_id text NOT NULL,
    name text NOT NULL,
    reason text NOT NULL,
    created_by text NOT NULL,
    created_at timestamp with time zone NOT NULL
);

CREATE TABLE public.backlog_placements (
    task_id text NOT NULL,
    group_id text,
    "position" integer DEFAULT 0 NOT NULL
);

CREATE TABLE public.comments (
    id text NOT NULL,
    target_type text NOT NULL,
    target_id text NOT NULL,
    author_id text NOT NULL,
    body text NOT NULL,
    reply_to text,
    created_at timestamp without time zone NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.curricula (
    id text NOT NULL,
    name text NOT NULL,
    department_id text NOT NULL,
    periods integer DEFAULT 1 NOT NULL,
    instructor_id text,
    term_id text,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.curriculum_departments (
    id text NOT NULL,
    curriculum_id text NOT NULL,
    department_id text NOT NULL
);

CREATE TABLE public.curriculum_placements (
    id text NOT NULL,
    term_id text NOT NULL,
    curriculum_id text NOT NULL,
    day integer NOT NULL,
    period integer NOT NULL,
    room_id text,
    candidate_count integer DEFAULT 0 NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.custom_field_values (
    id text NOT NULL,
    module_id text NOT NULL,
    field_id text NOT NULL,
    target_type text NOT NULL,
    target_id text NOT NULL,
    value jsonb,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.departments (
    id text NOT NULL,
    name text NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.events (
    id text NOT NULL,
    owner_id text NOT NULL,
    group_id text,
    title text NOT NULL,
    description text,
    start_time timestamp without time zone NOT NULL,
    end_time timestamp without time zone NOT NULL,
    is_all_day boolean DEFAULT false NOT NULL,
    location text,
    visibility text DEFAULT 'private'::text NOT NULL,
    plugin_id text,
    plugin_ref text,
    plugin_payload jsonb,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.group_events (
    id text NOT NULL,
    group_id text NOT NULL,
    title text NOT NULL,
    description text,
    date text NOT NULL,
    end_date text,
    all_day boolean DEFAULT true NOT NULL,
    period integer,
    duration integer DEFAULT 1,
    event_type text DEFAULT 'event'::text NOT NULL,
    created_by text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.group_members (
    id text NOT NULL,
    group_id text NOT NULL,
    user_id text NOT NULL,
    role text DEFAULT 'member'::text NOT NULL,
    joined_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.group_schedules (
    id text NOT NULL,
    group_id text NOT NULL,
    title text NOT NULL,
    description text,
    day integer NOT NULL,
    period integer NOT NULL,
    duration integer DEFAULT 1 NOT NULL,
    date text,
    schedule_type text DEFAULT 'recurring'::text NOT NULL,
    created_by text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    label text
);

CREATE TABLE public.groups (
    id text NOT NULL,
    name text NOT NULL,
    description text,
    created_by text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.holidays (
    id text NOT NULL,
    group_id text,
    name text NOT NULL,
    date text NOT NULL,
    end_date text,
    holiday_type text DEFAULT 'custom'::text NOT NULL,
    recurrence text DEFAULT 'none'::text NOT NULL,
    source text,
    created_by text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.instructor_available_slots (
    id text NOT NULL,
    instructor_id text NOT NULL,
    day integer NOT NULL,
    periods jsonb NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.instructors (
    id text NOT NULL,
    name text NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.integration_settings (
    id text NOT NULL,
    user_id text NOT NULL,
    service text NOT NULL,
    access_token text,
    refresh_token text,
    token_expires_at bigint,
    config jsonb DEFAULT '{}'::jsonb NOT NULL,
    is_active boolean DEFAULT true NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.issue_links (
    id text NOT NULL,
    from_type text NOT NULL,
    from_id text NOT NULL,
    to_type text NOT NULL,
    to_id text NOT NULL,
    link_type text NOT NULL,
    created_by text NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.machina_channel_monitors (
    id text NOT NULL,
    group_id text NOT NULL,
    platform text NOT NULL,
    channel_id text NOT NULL,
    channel_name text NOT NULL,
    webhook_endpoint_id text,
    is_active boolean DEFAULT true NOT NULL,
    created_by text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.machina_task_logs (
    id text NOT NULL,
    task_id text NOT NULL,
    action text NOT NULL,
    previous_value text,
    new_value text,
    reason text,
    trigger_message_id text,
    performed_by text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.machina_tasks (
    id text NOT NULL,
    group_id text NOT NULL,
    title text NOT NULL,
    description text,
    status text DEFAULT 'pending'::text NOT NULL,
    priority text DEFAULT 'medium'::text NOT NULL,
    assignee_id text,
    due_date text,
    source text DEFAULT 'auto'::text NOT NULL,
    source_platform text,
    source_message_id text,
    source_channel_id text,
    source_text text,
    confidence integer DEFAULT 0 NOT NULL,
    is_critical_path boolean DEFAULT false NOT NULL,
    relayed_to_pm boolean DEFAULT false NOT NULL,
    pm_task_id text,
    created_by text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.module_installations (
    id text NOT NULL,
    module_id text NOT NULL,
    package_name text NOT NULL,
    package_version text NOT NULL,
    manifest jsonb NOT NULL,
    installed_at timestamp without time zone DEFAULT now() NOT NULL,
    installed_by text
);

CREATE TABLE public.module_states (
    id text NOT NULL,
    module_id text NOT NULL,
    scope_type text NOT NULL,
    scope_id text,
    enabled boolean DEFAULT true NOT NULL,
    changed_at timestamp without time zone DEFAULT now() NOT NULL,
    changed_by text
);

CREATE TABLE public.my_plans (
    id text NOT NULL,
    user_id text NOT NULL,
    group_id text,
    name text NOT NULL,
    pattern_type text DEFAULT 'basic'::text NOT NULL,
    valid_from text,
    valid_until text,
    weekly_schedule jsonb DEFAULT '{}'::jsonb NOT NULL,
    is_active boolean DEFAULT true NOT NULL,
    priority integer DEFAULT 0 NOT NULL,
    created_at timestamp without time zone NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.notification_preferences (
    id text NOT NULL,
    user_id text NOT NULL,
    channel text NOT NULL,
    enabled_events jsonb DEFAULT '[]'::jsonb NOT NULL,
    reminder_day_before boolean DEFAULT true NOT NULL,
    reminder_day_before_time text DEFAULT '18:00'::text NOT NULL,
    reminder_morning_of boolean DEFAULT true NOT NULL,
    reminder_morning_of_time text DEFAULT '08:00'::text NOT NULL,
    reminder_before boolean DEFAULT true NOT NULL,
    reminder_before_minutes integer DEFAULT 15 NOT NULL,
    quiet_hours_start text DEFAULT '22:00'::text NOT NULL,
    quiet_hours_end text DEFAULT '07:00'::text NOT NULL
);

CREATE TABLE public.notification_templates (
    id text NOT NULL,
    event text NOT NULL,
    platform text DEFAULT 'all'::text NOT NULL,
    title text NOT NULL,
    body text NOT NULL,
    use_code_block boolean DEFAULT false NOT NULL,
    code_block_lang text,
    is_default boolean DEFAULT false NOT NULL,
    created_by text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.notifications (
    id text NOT NULL,
    user_id text NOT NULL,
    event text NOT NULL,
    channel text NOT NULL,
    title text NOT NULL,
    body text NOT NULL,
    is_read boolean DEFAULT false NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.personal_events (
    id text NOT NULL,
    user_id text NOT NULL,
    title text NOT NULL,
    description text,
    day integer NOT NULL,
    period integer NOT NULL,
    duration integer DEFAULT 1 NOT NULL,
    start_time text,
    end_time text,
    event_type text DEFAULT 'personal'::text NOT NULL,
    plan_id text,
    is_private boolean DEFAULT true NOT NULL,
    created_at timestamp without time zone NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.pf_implementation_links (
    team_id text NOT NULL,
    project_id text NOT NULL,
    subject_kind text NOT NULL,
    subject_id text NOT NULL,
    task_id text NOT NULL,
    specification_revision text NOT NULL,
    is_backlog integer DEFAULT 0 NOT NULL,
    actor_id text NOT NULL,
    note text NOT NULL,
    linked_at text NOT NULL
);

CREATE TABLE public.pf_implementation_reviews (
    id text NOT NULL,
    team_id text NOT NULL,
    project_id text NOT NULL,
    subject_kind text NOT NULL,
    subject_id text NOT NULL,
    fingerprint text NOT NULL,
    actor_id text NOT NULL,
    note text NOT NULL,
    confirmed_at text NOT NULL
);

CREATE TABLE public.pf_implementation_task_versions (
    task_id text NOT NULL,
    revision integer DEFAULT 0 NOT NULL
);

CREATE TABLE public.place_hooks (
    id text NOT NULL,
    user_id text NOT NULL,
    place_id text NOT NULL,
    event text NOT NULL,
    action_type text NOT NULL,
    action_config jsonb DEFAULT '{}'::jsonb NOT NULL,
    enabled boolean DEFAULT true NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    CONSTRAINT place_hooks_event_check CHECK ((event = ANY (ARRAY['enter'::text, 'leave'::text])))
);

CREATE TABLE public.place_visits (
    id text NOT NULL,
    user_id text NOT NULL,
    place_id text NOT NULL,
    entered_at timestamp without time zone NOT NULL,
    left_at timestamp without time zone
);

CREATE TABLE public.placement_state (
    user_id text NOT NULL,
    current_place_id text,
    last_lat double precision,
    last_lon double precision,
    last_seen_at timestamp without time zone,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.places (
    id text NOT NULL,
    user_id text NOT NULL,
    name text NOT NULL,
    lat double precision NOT NULL,
    lon double precision NOT NULL,
    radius_m integer DEFAULT 100 NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.plans (
    id text NOT NULL,
    user_id text NOT NULL,
    name text NOT NULL,
    description text,
    days jsonb DEFAULT '[]'::jsonb NOT NULL,
    start_period integer NOT NULL,
    duration integer DEFAULT 1 NOT NULL,
    event_type text DEFAULT 'personal'::text NOT NULL,
    is_private boolean DEFAULT true NOT NULL,
    is_active boolean DEFAULT true NOT NULL,
    created_at timestamp without time zone NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.pm_analytics_cache (
    id text NOT NULL,
    project_id text NOT NULL,
    report_type text NOT NULL,
    data jsonb DEFAULT '{}'::jsonb NOT NULL,
    generated_at text NOT NULL,
    expires_at text NOT NULL
);

CREATE TABLE public.pm_conflicts (
    id text NOT NULL,
    task_id text NOT NULL,
    project_id text NOT NULL,
    local_version jsonb DEFAULT '{}'::jsonb NOT NULL,
    external_version jsonb DEFAULT '{}'::jsonb NOT NULL,
    base_version jsonb DEFAULT '{}'::jsonb NOT NULL,
    resolution text DEFAULT 'manual'::text NOT NULL,
    resolved_data jsonb,
    status text DEFAULT 'pending'::text NOT NULL,
    created_at_text text NOT NULL,
    resolved_at text
);

CREATE TABLE public.pm_milestones (
    id text NOT NULL,
    project_id text NOT NULL,
    external_id text NOT NULL,
    title text NOT NULL,
    description text,
    due_date text,
    state text DEFAULT 'open'::text NOT NULL,
    external_updated_at text,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.pm_projects (
    id text NOT NULL,
    name text NOT NULL,
    source text NOT NULL,
    source_config jsonb DEFAULT '{}'::jsonb NOT NULL,
    sync_interval_minutes integer DEFAULT 15 NOT NULL,
    last_synced_at text,
    owner_id text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL,
    last_sync_result jsonb,
    reminder_settings jsonb
);

CREATE TABLE public.pm_task_snapshots (
    id text NOT NULL,
    task_id text NOT NULL,
    change_type text NOT NULL,
    changed_fields jsonb DEFAULT '{}'::jsonb NOT NULL,
    snapshot_data jsonb DEFAULT '{}'::jsonb NOT NULL,
    detected_at text NOT NULL
);

CREATE TABLE public.pm_task_validations (
    id text NOT NULL,
    task_id text NOT NULL,
    score integer DEFAULT 0 NOT NULL,
    issues jsonb DEFAULT '[]'::jsonb NOT NULL,
    suggestions jsonb DEFAULT '[]'::jsonb NOT NULL,
    related_commits jsonb DEFAULT '[]'::jsonb NOT NULL,
    test_files jsonb DEFAULT '[]'::jsonb NOT NULL,
    validated_at text NOT NULL
);

CREATE TABLE public.pm_tasks (
    id text NOT NULL,
    project_id text NOT NULL,
    external_id text NOT NULL,
    external_url text,
    title text NOT NULL,
    description text,
    status text DEFAULT 'open'::text NOT NULL,
    priority text DEFAULT 'medium'::text NOT NULL,
    assignees jsonb DEFAULT '[]'::jsonb NOT NULL,
    labels jsonb DEFAULT '[]'::jsonb NOT NULL,
    due_date text,
    milestone_external_id text,
    milestone_name text,
    estimated_hours real,
    blocked_by jsonb DEFAULT '[]'::jsonb NOT NULL,
    description_hash text,
    dirty_flag integer DEFAULT 0 NOT NULL,
    local_updated_at text,
    external_updated_at text,
    last_synced_at text,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.project_refs (
    code text NOT NULL,
    name text NOT NULL,
    team_ids jsonb NOT NULL,
    synced_at timestamp without time zone NOT NULL,
    removed_at timestamp without time zone
);

CREATE TABLE public.reminders (
    id text NOT NULL,
    user_id text NOT NULL,
    title text NOT NULL,
    description text,
    remind_at text NOT NULL,
    repeat_rule text DEFAULT 'none'::text NOT NULL,
    status text DEFAULT 'pending'::text NOT NULL,
    source text DEFAULT 'web'::text NOT NULL,
    original_text text,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.reservations (
    id text NOT NULL,
    group_id text NOT NULL,
    title text NOT NULL,
    day integer NOT NULL,
    period integer NOT NULL,
    room_id text NOT NULL,
    created_by text NOT NULL,
    participants jsonb DEFAULT '[]'::jsonb NOT NULL,
    status text DEFAULT 'pending'::text NOT NULL,
    note text DEFAULT ''::text NOT NULL,
    version integer DEFAULT 1 NOT NULL,
    created_at timestamp without time zone NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.rooms (
    id text NOT NULL,
    name text NOT NULL,
    capacity integer NOT NULL,
    type text NOT NULL,
    equipment jsonb DEFAULT '[]'::jsonb NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.schedule_entries (
    id text NOT NULL,
    day integer NOT NULL,
    period integer NOT NULL,
    curriculum_id text NOT NULL,
    room_id text,
    instructor_id text NOT NULL,
    candidate_count integer DEFAULT 0 NOT NULL,
    is_confirmed boolean DEFAULT false NOT NULL,
    term_id text NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.scheduling_results (
    id text NOT NULL,
    group_id text NOT NULL,
    status text DEFAULT 'draft'::text NOT NULL,
    placements jsonb DEFAULT '[]'::jsonb NOT NULL,
    total_score integer DEFAULT 0 NOT NULL,
    created_by text NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.scheduling_tasks (
    id text NOT NULL,
    group_id text NOT NULL,
    title text NOT NULL,
    duration integer DEFAULT 1 NOT NULL,
    priority integer DEFAULT 0 NOT NULL,
    preferred_days jsonb DEFAULT '[]'::jsonb NOT NULL,
    preferred_periods jsonb DEFAULT '[]'::jsonb NOT NULL,
    instructor_id text,
    status text DEFAULT 'pending'::text NOT NULL,
    created_by text NOT NULL,
    created_at timestamp without time zone NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.sessions (
    id text NOT NULL,
    user_id text NOT NULL,
    refresh_token text NOT NULL,
    expires_at timestamp without time zone NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.sprint_changes (
    id text NOT NULL,
    sprint_id text NOT NULL,
    kind text NOT NULL,
    actor_id text NOT NULL,
    reason text NOT NULL,
    before_json text NOT NULL,
    after_json text NOT NULL,
    created_at text NOT NULL,
    event_order bigint NOT NULL
);

ALTER TABLE public.sprint_changes ALTER COLUMN event_order ADD GENERATED ALWAYS AS IDENTITY (
    SEQUENCE NAME public.sprint_changes_event_order_seq
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1
);

CREATE TABLE public.sprint_gate_events (
    event_id text NOT NULL,
    team_id text NOT NULL,
    sprint_id text NOT NULL,
    request_hash text NOT NULL,
    outcome text NOT NULL,
    reason text NOT NULL,
    created_at text NOT NULL
);

CREATE TABLE public.sprint_gate_history (
    event_id text NOT NULL,
    team_id text NOT NULL,
    sprint_id text NOT NULL,
    action text NOT NULL,
    actor_id text,
    reason text NOT NULL,
    phase text NOT NULL,
    revision integer NOT NULL,
    created_at text NOT NULL,
    state_json text NOT NULL,
    snapshot_json text NOT NULL
);

CREATE TABLE public.sprint_gate_outbox (
    team_id text NOT NULL,
    sprint_id text NOT NULL,
    revision integer NOT NULL,
    payload_json text NOT NULL,
    status text NOT NULL,
    thread_url text,
    last_error text
);

CREATE TABLE public.sprint_gates (
    team_id text NOT NULL,
    sprint_id text NOT NULL,
    revision integer NOT NULL,
    state_json text NOT NULL,
    retrospective text DEFAULT ''::text NOT NULL,
    next_sprint_id text
);

CREATE TABLE public.sprint_scrum_master_events (
    id text NOT NULL,
    team_id text NOT NULL,
    sprint_id text,
    action text NOT NULL,
    actor_id text NOT NULL,
    gate_event_id text,
    created_at text NOT NULL
);

CREATE TABLE public.sprint_scrum_masters (
    team_id text NOT NULL,
    holder text NOT NULL,
    client_id text,
    assigned_by text NOT NULL,
    assigned_at text NOT NULL,
    CONSTRAINT sprint_scrum_masters_holder_check CHECK ((holder = 'terpsichore'::text))
);

CREATE TABLE public.sprint_transfers (
    id text NOT NULL,
    from_team_id text NOT NULL,
    to_team_id text NOT NULL,
    actor_id text NOT NULL,
    moved_ids_json text NOT NULL,
    created_at text NOT NULL,
    reverses_id text
);

CREATE TABLE public.sprints (
    id text NOT NULL,
    team_id text NOT NULL,
    name text NOT NULL,
    goal text,
    starts_on text NOT NULL,
    ends_on text NOT NULL,
    status text NOT NULL,
    capacity_minutes integer,
    approved_by text,
    approved_at timestamp with time zone,
    created_by text NOT NULL,
    created_at timestamp with time zone,
    updated_at timestamp with time zone,
    cadence_days integer,
    original_ends_on text,
    buffer_ends_on text,
    revision integer DEFAULT 0 NOT NULL
);

CREATE TABLE public.sync_logs (
    id text NOT NULL,
    user_id text NOT NULL,
    service text NOT NULL,
    action text NOT NULL,
    local_event_id text,
    external_id text,
    status text NOT NULL,
    error_message text,
    created_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.task_chat_lease (
    id text NOT NULL,
    owner text NOT NULL,
    expires_at text NOT NULL
);

CREATE TABLE public.task_chat_records (
    team_id text NOT NULL,
    kind text NOT NULL,
    id text NOT NULL,
    state text NOT NULL,
    revision integer NOT NULL,
    body text NOT NULL,
    updated_at text NOT NULL
);

CREATE TABLE public.task_notifications (
    id text NOT NULL,
    task_id text,
    team_id text,
    event text NOT NULL,
    channel text NOT NULL,
    dedupe_key text NOT NULL,
    payload jsonb NOT NULL,
    status text NOT NULL,
    attempts integer DEFAULT 0 NOT NULL,
    last_error text,
    created_at timestamp without time zone NOT NULL,
    sent_at timestamp without time zone
);

CREATE TABLE public.task_spec_reviews (
    id text NOT NULL,
    task_id text NOT NULL,
    actor_id text NOT NULL,
    reason text NOT NULL,
    before_json text NOT NULL,
    after_json text NOT NULL,
    spec_json text NOT NULL,
    created_at text NOT NULL
);

CREATE TABLE public.tasks (
    id text NOT NULL,
    owner_id text NOT NULL,
    assignee_id text,
    group_id text,
    project_id text,
    title text NOT NULL,
    description text,
    requirements text,
    status text DEFAULT 'open'::text NOT NULL,
    priority text DEFAULT 'medium'::text NOT NULL,
    deadline timestamp without time zone,
    estimated_minutes integer,
    plugin_id text,
    plugin_ref text,
    plugin_payload jsonb,
    completed_at timestamp without time zone,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL,
    team_id text,
    lane text DEFAULT 'daily'::text NOT NULL,
    sprint_id text,
    source text,
    source_ref text,
    completed_by text,
    completion_score double precision,
    completion_evidence jsonb,
    duration_days integer,
    estimate_source text,
    deadline_source text,
    story_points integer,
    blocked_by jsonb DEFAULT '[]'::jsonb NOT NULL,
    carried_from_sprint_id text,
    actual_minutes integer DEFAULT 0 NOT NULL,
    kind text DEFAULT 'task'::text NOT NULL,
    creator_type text DEFAULT 'human'::text NOT NULL,
    category text,
    executor_type text DEFAULT 'human'::text NOT NULL,
    ai_executor text,
    is_critical_path boolean DEFAULT false NOT NULL,
    slack_days double precision,
    critical_path_error text,
    critical_path_computed_at timestamp without time zone,
    public_hidden boolean DEFAULT false NOT NULL,
    public_summary text
);

CREATE TABLE public.team_members (
    team_id text NOT NULL,
    user_id text NOT NULL,
    role text NOT NULL
);

CREATE TABLE public.team_refs (
    id text NOT NULL,
    slug text NOT NULL,
    name text NOT NULL,
    cc_settings jsonb NOT NULL,
    settings jsonb NOT NULL,
    synced_at timestamp without time zone NOT NULL
);

CREATE TABLE public.terms (
    id text NOT NULL,
    name text NOT NULL,
    start_date text NOT NULL,
    end_date text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.terpsichore_plans (
    team_id text NOT NULL,
    scope_key text NOT NULL,
    input_json text NOT NULL,
    revision integer NOT NULL,
    actor_id text NOT NULL,
    updated_at text NOT NULL
);

CREATE TABLE public.terpsichore_runs (
    id text NOT NULL,
    team_id text NOT NULL,
    project_id text NOT NULL,
    actor_id text NOT NULL,
    task_ids text NOT NULL,
    manifest_json text NOT NULL,
    state text NOT NULL,
    run_id text,
    created_at text NOT NULL
);

CREATE TABLE public.user_preferences (
    user_id text NOT NULL,
    key text NOT NULL,
    value text NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.user_project_roles (
    id text NOT NULL,
    user_id text NOT NULL,
    group_id text NOT NULL,
    role_name text NOT NULL,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL
);

CREATE TABLE public.users (
    id text NOT NULL,
    major text,
    calendar_access_id text,
    created_at timestamp without time zone DEFAULT now() NOT NULL,
    updated_at timestamp without time zone DEFAULT now() NOT NULL,
    name text,
    email text,
    role text DEFAULT 'general'::text,
    password_hash text,
    google_id text,
    google_access_token text,
    google_refresh_token text,
    google_token_expires_at bigint,
    google_scopes jsonb,
    last_login_at timestamp without time zone
);

CREATE TABLE public.votes (
    id text NOT NULL,
    event_id text NOT NULL,
    candidate_id text NOT NULL,
    user_id text NOT NULL,
    answer text NOT NULL,
    is_auto_reply boolean DEFAULT false NOT NULL,
    comment text DEFAULT ''::text NOT NULL,
    created_at timestamp without time zone NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.voting_candidates (
    id text NOT NULL,
    event_id text NOT NULL,
    label text NOT NULL,
    sort_order integer DEFAULT 0 NOT NULL
);

CREATE TABLE public.voting_events (
    id text NOT NULL,
    title text NOT NULL,
    description text DEFAULT ''::text NOT NULL,
    created_by text NOT NULL,
    deadline text,
    status text DEFAULT 'open'::text NOT NULL,
    created_at timestamp without time zone NOT NULL,
    updated_at timestamp without time zone NOT NULL
);

CREATE TABLE public.webhook_delivery_logs (
    id text NOT NULL,
    webhook_id text NOT NULL,
    delivery_id text NOT NULL,
    event text NOT NULL,
    status_code integer,
    success boolean NOT NULL,
    retry_count integer DEFAULT 0 NOT NULL,
    latency_ms integer DEFAULT 0 NOT NULL,
    created_at timestamp without time zone NOT NULL
);

CREATE TABLE public.webhook_endpoints (
    id text NOT NULL,
    url text NOT NULL,
    events jsonb DEFAULT '[]'::jsonb NOT NULL,
    secret text NOT NULL,
    is_active boolean DEFAULT true NOT NULL,
    created_by text NOT NULL,
    fail_count integer DEFAULT 0 NOT NULL,
    last_delivered_at timestamp without time zone,
    created_at timestamp without time zone NOT NULL
);

ALTER TABLE ONLY public.api_clients
    ADD CONSTRAINT api_clients_client_id_key UNIQUE (client_id);

ALTER TABLE ONLY public.api_clients
    ADD CONSTRAINT api_clients_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.app_settings
    ADD CONSTRAINT app_settings_pkey PRIMARY KEY (key);

ALTER TABLE ONLY public.autonomous_sprint_events
    ADD CONSTRAINT autonomous_sprint_events_pkey PRIMARY KEY (run_id, revision);

ALTER TABLE ONLY public.autonomous_sprint_runs
    ADD CONSTRAINT autonomous_sprint_runs_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.autonomous_sprint_runs
    ADD CONSTRAINT autonomous_sprint_runs_team_id_key UNIQUE (team_id);

ALTER TABLE ONLY public.backlog_groups
    ADD CONSTRAINT backlog_groups_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.backlog_placements
    ADD CONSTRAINT backlog_placements_pkey PRIMARY KEY (task_id);

ALTER TABLE ONLY public.comments
    ADD CONSTRAINT comments_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.curricula
    ADD CONSTRAINT curricula_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.curriculum_departments
    ADD CONSTRAINT curriculum_departments_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.curriculum_placements
    ADD CONSTRAINT curriculum_placements_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.custom_field_values
    ADD CONSTRAINT custom_field_values_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.departments
    ADD CONSTRAINT departments_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.events
    ADD CONSTRAINT events_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.group_events
    ADD CONSTRAINT group_events_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.group_members
    ADD CONSTRAINT group_members_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.group_schedules
    ADD CONSTRAINT group_schedules_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.groups
    ADD CONSTRAINT groups_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.holidays
    ADD CONSTRAINT holidays_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.instructor_available_slots
    ADD CONSTRAINT instructor_available_slots_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.instructors
    ADD CONSTRAINT instructors_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.integration_settings
    ADD CONSTRAINT integration_settings_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.integration_settings
    ADD CONSTRAINT integration_settings_user_id_service_key UNIQUE (user_id, service);

ALTER TABLE ONLY public.issue_links
    ADD CONSTRAINT issue_links_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.machina_channel_monitors
    ADD CONSTRAINT machina_channel_monitors_group_id_platform_channel_id_key UNIQUE (group_id, platform, channel_id);

ALTER TABLE ONLY public.machina_channel_monitors
    ADD CONSTRAINT machina_channel_monitors_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.machina_task_logs
    ADD CONSTRAINT machina_task_logs_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.machina_tasks
    ADD CONSTRAINT machina_tasks_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.module_installations
    ADD CONSTRAINT module_installations_module_id_key UNIQUE (module_id);

ALTER TABLE ONLY public.module_installations
    ADD CONSTRAINT module_installations_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.module_states
    ADD CONSTRAINT module_states_module_id_scope_type_scope_id_key UNIQUE (module_id, scope_type, scope_id);

ALTER TABLE ONLY public.module_states
    ADD CONSTRAINT module_states_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.my_plans
    ADD CONSTRAINT my_plans_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.notification_preferences
    ADD CONSTRAINT notification_preferences_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.notification_templates
    ADD CONSTRAINT notification_templates_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.notifications
    ADD CONSTRAINT notifications_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.personal_events
    ADD CONSTRAINT personal_events_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pf_implementation_links
    ADD CONSTRAINT pf_implementation_links_pkey PRIMARY KEY (team_id, project_id, subject_kind, subject_id, task_id);

ALTER TABLE ONLY public.pf_implementation_reviews
    ADD CONSTRAINT pf_implementation_reviews_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pf_implementation_reviews
    ADD CONSTRAINT pf_implementation_reviews_team_id_project_id_subject_kind_s_key UNIQUE (team_id, project_id, subject_kind, subject_id, fingerprint);

ALTER TABLE ONLY public.pf_implementation_task_versions
    ADD CONSTRAINT pf_implementation_task_versions_pkey PRIMARY KEY (task_id);

ALTER TABLE ONLY public.place_hooks
    ADD CONSTRAINT place_hooks_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.place_visits
    ADD CONSTRAINT place_visits_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.placement_state
    ADD CONSTRAINT placement_state_pkey PRIMARY KEY (user_id);

ALTER TABLE ONLY public.places
    ADD CONSTRAINT places_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.plans
    ADD CONSTRAINT plans_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pm_analytics_cache
    ADD CONSTRAINT pm_analytics_cache_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pm_conflicts
    ADD CONSTRAINT pm_conflicts_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pm_milestones
    ADD CONSTRAINT pm_milestones_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pm_projects
    ADD CONSTRAINT pm_projects_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pm_task_snapshots
    ADD CONSTRAINT pm_task_snapshots_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pm_task_validations
    ADD CONSTRAINT pm_task_validations_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.pm_tasks
    ADD CONSTRAINT pm_tasks_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.project_refs
    ADD CONSTRAINT project_refs_pkey PRIMARY KEY (code);

ALTER TABLE ONLY public.reminders
    ADD CONSTRAINT reminders_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.reservations
    ADD CONSTRAINT reservations_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.rooms
    ADD CONSTRAINT rooms_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.schedule_entries
    ADD CONSTRAINT schedule_entries_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.scheduling_results
    ADD CONSTRAINT scheduling_results_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.scheduling_tasks
    ADD CONSTRAINT scheduling_tasks_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.sessions
    ADD CONSTRAINT sessions_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.sessions
    ADD CONSTRAINT sessions_refresh_token_unique UNIQUE (refresh_token);

ALTER TABLE ONLY public.sprint_changes
    ADD CONSTRAINT sprint_changes_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.sprint_gate_events
    ADD CONSTRAINT sprint_gate_events_pkey PRIMARY KEY (event_id);

ALTER TABLE ONLY public.sprint_gate_history
    ADD CONSTRAINT sprint_gate_history_pkey PRIMARY KEY (event_id);

ALTER TABLE ONLY public.sprint_gate_outbox
    ADD CONSTRAINT sprint_gate_outbox_pkey PRIMARY KEY (team_id, sprint_id);

ALTER TABLE ONLY public.sprint_gates
    ADD CONSTRAINT sprint_gates_pkey PRIMARY KEY (team_id, sprint_id);

ALTER TABLE ONLY public.sprint_scrum_master_events
    ADD CONSTRAINT sprint_scrum_master_events_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.sprint_scrum_masters
    ADD CONSTRAINT sprint_scrum_masters_pkey PRIMARY KEY (team_id);

ALTER TABLE ONLY public.sprint_transfers
    ADD CONSTRAINT sprint_transfers_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.sprint_transfers
    ADD CONSTRAINT sprint_transfers_reverses_id_key UNIQUE (reverses_id);

ALTER TABLE ONLY public.sprints
    ADD CONSTRAINT sprints_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.sync_logs
    ADD CONSTRAINT sync_logs_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.task_chat_lease
    ADD CONSTRAINT task_chat_lease_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.task_chat_records
    ADD CONSTRAINT task_chat_records_pkey PRIMARY KEY (team_id, kind, id);

ALTER TABLE ONLY public.task_notifications
    ADD CONSTRAINT task_notifications_dedupe_key_key UNIQUE (dedupe_key);

ALTER TABLE ONLY public.task_notifications
    ADD CONSTRAINT task_notifications_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.task_spec_reviews
    ADD CONSTRAINT task_spec_reviews_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.tasks
    ADD CONSTRAINT tasks_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.team_members
    ADD CONSTRAINT team_members_pkey PRIMARY KEY (team_id, user_id);

ALTER TABLE ONLY public.team_refs
    ADD CONSTRAINT team_refs_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.terms
    ADD CONSTRAINT terms_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.terpsichore_plans
    ADD CONSTRAINT terpsichore_plans_pkey PRIMARY KEY (team_id, scope_key);

ALTER TABLE ONLY public.terpsichore_runs
    ADD CONSTRAINT terpsichore_runs_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.group_members
    ADD CONSTRAINT unique_group_member UNIQUE (group_id, user_id);

ALTER TABLE ONLY public.personal_events
    ADD CONSTRAINT unique_personal_slot UNIQUE (user_id, day, period);

ALTER TABLE ONLY public.curriculum_placements
    ADD CONSTRAINT unique_placement_slot UNIQUE (term_id, day, period, room_id);

ALTER TABLE ONLY public.schedule_entries
    ADD CONSTRAINT unique_slot_per_room UNIQUE (day, period, room_id, term_id);

ALTER TABLE ONLY public.notification_preferences
    ADD CONSTRAINT unique_user_channel UNIQUE (user_id, channel);

ALTER TABLE ONLY public.user_preferences
    ADD CONSTRAINT unique_user_pref UNIQUE (user_id, key);

ALTER TABLE ONLY public.votes
    ADD CONSTRAINT unique_vote_per_user_candidate UNIQUE (event_id, candidate_id, user_id);

ALTER TABLE ONLY public.user_project_roles
    ADD CONSTRAINT user_project_roles_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.user_project_roles
    ADD CONSTRAINT user_project_roles_user_id_group_id_role_name_key UNIQUE (user_id, group_id, role_name);

ALTER TABLE ONLY public.users
    ADD CONSTRAINT users_email_key UNIQUE (email);

ALTER TABLE ONLY public.users
    ADD CONSTRAINT users_google_id_key UNIQUE (google_id);

ALTER TABLE ONLY public.users
    ADD CONSTRAINT users_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.votes
    ADD CONSTRAINT votes_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.voting_candidates
    ADD CONSTRAINT voting_candidates_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.voting_events
    ADD CONSTRAINT voting_events_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.webhook_delivery_logs
    ADD CONSTRAINT webhook_delivery_logs_pkey PRIMARY KEY (id);

ALTER TABLE ONLY public.webhook_endpoints
    ADD CONSTRAINT webhook_endpoints_pkey PRIMARY KEY (id);

CREATE INDEX idx_api_client_client_id ON public.api_clients USING btree (client_id);

CREATE INDEX idx_api_client_user ON public.api_clients USING btree (user_id);

CREATE INDEX idx_available_slots_instructor ON public.instructor_available_slots USING btree (instructor_id);

CREATE INDEX idx_candidate_event ON public.voting_candidates USING btree (event_id);

CREATE INDEX idx_cd_curriculum ON public.curriculum_departments USING btree (curriculum_id);

CREATE INDEX idx_cd_department ON public.curriculum_departments USING btree (department_id);

CREATE INDEX idx_cfv_target ON public.custom_field_values USING btree (target_type, target_id);

CREATE INDEX idx_comment_author ON public.comments USING btree (author_id);

CREATE INDEX idx_comment_target ON public.comments USING btree (target_type, target_id, created_at);

CREATE INDEX idx_curricula_department ON public.curricula USING btree (department_id);

CREATE INDEX idx_curricula_instructor ON public.curricula USING btree (instructor_id);

CREATE INDEX idx_delivery_webhook ON public.webhook_delivery_logs USING btree (webhook_id);

CREATE INDEX idx_event_group ON public.events USING btree (group_id);

CREATE INDEX idx_event_owner ON public.events USING btree (owner_id);

CREATE INDEX idx_event_plugin ON public.events USING btree (plugin_id);

CREATE INDEX idx_event_start ON public.events USING btree (start_time);

CREATE INDEX idx_group_event_date ON public.group_events USING btree (date);

CREATE INDEX idx_group_event_group ON public.group_events USING btree (group_id);

CREATE INDEX idx_group_member_group ON public.group_members USING btree (group_id);

CREATE INDEX idx_group_member_user ON public.group_members USING btree (user_id);

CREATE INDEX idx_group_schedule_date ON public.group_schedules USING btree (date);

CREATE INDEX idx_group_schedule_group ON public.group_schedules USING btree (group_id);

CREATE INDEX idx_holiday_date ON public.holidays USING btree (date);

CREATE INDEX idx_holiday_group ON public.holidays USING btree (group_id);

CREATE INDEX idx_holiday_type ON public.holidays USING btree (holiday_type);

CREATE INDEX idx_integration_user ON public.integration_settings USING btree (user_id);

CREATE INDEX idx_link_to ON public.issue_links USING btree (to_type, to_id);

CREATE INDEX idx_machina_log_task ON public.machina_task_logs USING btree (task_id);

CREATE INDEX idx_machina_monitor_group ON public.machina_channel_monitors USING btree (group_id);

CREATE INDEX idx_machina_task_assignee ON public.machina_tasks USING btree (assignee_id);

CREATE INDEX idx_machina_task_due ON public.machina_tasks USING btree (due_date);

CREATE INDEX idx_machina_task_group ON public.machina_tasks USING btree (group_id);

CREATE INDEX idx_machina_task_priority ON public.machina_tasks USING btree (priority);

CREATE INDEX idx_machina_task_status ON public.machina_tasks USING btree (status);

CREATE INDEX idx_module_states_lookup ON public.module_states USING btree (module_id, scope_type, scope_id);

CREATE INDEX idx_myplan_group ON public.my_plans USING btree (group_id);

CREATE INDEX idx_myplan_user ON public.my_plans USING btree (user_id);

CREATE INDEX idx_notification_user ON public.notifications USING btree (user_id);

CREATE INDEX idx_personal_event_plan ON public.personal_events USING btree (plan_id);

CREATE INDEX idx_personal_event_user ON public.personal_events USING btree (user_id);

CREATE INDEX idx_pf_implementation_task ON public.pf_implementation_links USING btree (task_id);

CREATE UNIQUE INDEX idx_pf_review_source ON public.tasks USING btree (source_ref) WHERE (source = 'praeforma-review'::text);

CREATE INDEX idx_place_hooks_place ON public.place_hooks USING btree (place_id);

CREATE INDEX idx_place_visits_user_entered ON public.place_visits USING btree (user_id, entered_at DESC);

CREATE INDEX idx_placement_curriculum ON public.curriculum_placements USING btree (curriculum_id);

CREATE INDEX idx_placement_term ON public.curriculum_placements USING btree (term_id);

CREATE INDEX idx_places_user ON public.places USING btree (user_id);

CREATE INDEX idx_plan_user ON public.plans USING btree (user_id);

CREATE INDEX idx_pm_cache_project_type ON public.pm_analytics_cache USING btree (project_id, report_type);

CREATE INDEX idx_pm_conflicts_project ON public.pm_conflicts USING btree (project_id);

CREATE INDEX idx_pm_conflicts_status ON public.pm_conflicts USING btree (status);

CREATE INDEX idx_pm_milestones_project ON public.pm_milestones USING btree (project_id);

CREATE INDEX idx_pm_projects_owner ON public.pm_projects USING btree (owner_id);

CREATE INDEX idx_pm_snapshots_task ON public.pm_task_snapshots USING btree (task_id);

CREATE INDEX idx_pm_tasks_dirty ON public.pm_tasks USING btree (dirty_flag);

CREATE INDEX idx_pm_tasks_due_date ON public.pm_tasks USING btree (due_date);

CREATE INDEX idx_pm_tasks_project ON public.pm_tasks USING btree (project_id);

CREATE INDEX idx_pm_tasks_status ON public.pm_tasks USING btree (status);

CREATE INDEX idx_pm_validations_task ON public.pm_task_validations USING btree (task_id);

CREATE INDEX idx_reminder_remind_at ON public.reminders USING btree (remind_at);

CREATE INDEX idx_reminder_status ON public.reminders USING btree (status);

CREATE INDEX idx_reminder_user ON public.reminders USING btree (user_id);

CREATE INDEX idx_reservation_group ON public.reservations USING btree (group_id);

CREATE INDEX idx_reservation_room_slot ON public.reservations USING btree (room_id, day, period);

CREATE INDEX idx_schedule_instructor ON public.schedule_entries USING btree (instructor_id);

CREATE INDEX idx_schedule_term ON public.schedule_entries USING btree (term_id);

CREATE INDEX idx_schresult_group ON public.scheduling_results USING btree (group_id);

CREATE INDEX idx_schtask_group ON public.scheduling_tasks USING btree (group_id);

CREATE INDEX idx_schtask_status ON public.scheduling_tasks USING btree (status);

CREATE INDEX idx_sprint_changes ON public.sprint_changes USING btree (sprint_id, created_at);

CREATE INDEX idx_sprint_gate_history ON public.sprint_gate_history USING btree (team_id, sprint_id, revision);

CREATE INDEX idx_sprint_team ON public.sprints USING btree (team_id);

CREATE INDEX idx_sync_log_service ON public.sync_logs USING btree (service);

CREATE INDEX idx_sync_log_user ON public.sync_logs USING btree (user_id);

CREATE INDEX idx_task_assignee ON public.tasks USING btree (assignee_id);

CREATE INDEX idx_task_assignee_updated ON public.tasks USING btree (assignee_id, updated_at, id);

CREATE INDEX idx_task_chat_pending ON public.task_chat_records USING btree (kind, state, updated_at);

CREATE INDEX idx_task_completed_at ON public.tasks USING btree (completed_at);

CREATE INDEX idx_task_deadline ON public.tasks USING btree (deadline);

CREATE INDEX idx_task_group ON public.tasks USING btree (group_id);

CREATE INDEX idx_task_notifications_status ON public.task_notifications USING btree (status);

CREATE INDEX idx_task_owner ON public.tasks USING btree (owner_id);

CREATE INDEX idx_task_owner_updated ON public.tasks USING btree (owner_id, updated_at, id);

CREATE INDEX idx_task_plugin ON public.tasks USING btree (plugin_id);

CREATE INDEX idx_task_project ON public.tasks USING btree (project_id);

CREATE INDEX idx_task_spec_reviews ON public.task_spec_reviews USING btree (task_id, created_at);

CREATE INDEX idx_task_sprint ON public.tasks USING btree (sprint_id);

CREATE INDEX idx_task_status ON public.tasks USING btree (status);

CREATE INDEX idx_task_team_lane ON public.tasks USING btree (team_id, lane);

CREATE INDEX idx_task_team_updated ON public.tasks USING btree (team_id, updated_at, id);

CREATE INDEX idx_task_updated ON public.tasks USING btree (updated_at, id);

CREATE UNIQUE INDEX idx_terpsichore_active_run ON public.terpsichore_runs USING btree (team_id, project_id) WHERE (state = ANY (ARRAY['submitting'::text, 'running'::text, 'unknown'::text]));

CREATE INDEX idx_user_project_roles_group ON public.user_project_roles USING btree (group_id);

CREATE INDEX idx_user_project_roles_user ON public.user_project_roles USING btree (user_id);

CREATE INDEX idx_vote_event ON public.votes USING btree (event_id);

CREATE INDEX idx_vote_user ON public.votes USING btree (user_id);

CREATE UNIQUE INDEX uniq_cfv ON public.custom_field_values USING btree (module_id, field_id, target_type, target_id);

CREATE UNIQUE INDEX uniq_link ON public.issue_links USING btree (from_type, from_id, to_type, to_id, link_type);

CREATE UNIQUE INDEX uniq_task_source_ref ON public.tasks USING btree (source, source_ref) WHERE ((source IS NOT NULL) AND (source_ref IS NOT NULL));

CREATE TRIGGER pf_implementation_task_changed AFTER DELETE OR UPDATE ON public.tasks FOR EACH ROW EXECUTE FUNCTION public.pf_implementation_task_changed();

ALTER TABLE ONLY public.api_clients
    ADD CONSTRAINT api_clients_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.backlog_placements
    ADD CONSTRAINT backlog_placements_group_id_fkey FOREIGN KEY (group_id) REFERENCES public.backlog_groups(id) ON DELETE SET NULL;

ALTER TABLE ONLY public.backlog_placements
    ADD CONSTRAINT backlog_placements_task_id_fkey FOREIGN KEY (task_id) REFERENCES public.tasks(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.comments
    ADD CONSTRAINT comments_author_id_fkey FOREIGN KEY (author_id) REFERENCES public.users(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.curricula
    ADD CONSTRAINT curricula_department_id_departments_id_fk FOREIGN KEY (department_id) REFERENCES public.departments(id);

ALTER TABLE ONLY public.curricula
    ADD CONSTRAINT curricula_instructor_id_instructors_id_fk FOREIGN KEY (instructor_id) REFERENCES public.instructors(id);

ALTER TABLE ONLY public.curricula
    ADD CONSTRAINT curricula_term_id_terms_id_fk FOREIGN KEY (term_id) REFERENCES public.terms(id);

ALTER TABLE ONLY public.curriculum_departments
    ADD CONSTRAINT curriculum_departments_curriculum_id_curricula_id_fk FOREIGN KEY (curriculum_id) REFERENCES public.curricula(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.curriculum_departments
    ADD CONSTRAINT curriculum_departments_department_id_departments_id_fk FOREIGN KEY (department_id) REFERENCES public.departments(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.curriculum_placements
    ADD CONSTRAINT curriculum_placements_curriculum_id_curricula_id_fk FOREIGN KEY (curriculum_id) REFERENCES public.curricula(id);

ALTER TABLE ONLY public.curriculum_placements
    ADD CONSTRAINT curriculum_placements_term_id_terms_id_fk FOREIGN KEY (term_id) REFERENCES public.terms(id);

ALTER TABLE ONLY public.group_events
    ADD CONSTRAINT group_events_group_id_fkey FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.group_members
    ADD CONSTRAINT group_members_group_id_fkey FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.group_members
    ADD CONSTRAINT group_members_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.group_schedules
    ADD CONSTRAINT group_schedules_group_id_fkey FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.instructor_available_slots
    ADD CONSTRAINT instructor_available_slots_instructor_id_instructors_id_fk FOREIGN KEY (instructor_id) REFERENCES public.instructors(id);

ALTER TABLE ONLY public.integration_settings
    ADD CONSTRAINT integration_settings_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.issue_links
    ADD CONSTRAINT issue_links_created_by_fkey FOREIGN KEY (created_by) REFERENCES public.users(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.machina_channel_monitors
    ADD CONSTRAINT machina_channel_monitors_group_id_fkey FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.machina_task_logs
    ADD CONSTRAINT machina_task_logs_task_id_fkey FOREIGN KEY (task_id) REFERENCES public.machina_tasks(id);

ALTER TABLE ONLY public.machina_tasks
    ADD CONSTRAINT machina_tasks_group_id_fkey FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.my_plans
    ADD CONSTRAINT my_plans_user_id_users_id_fk FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.personal_events
    ADD CONSTRAINT personal_events_user_id_users_id_fk FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.place_hooks
    ADD CONSTRAINT place_hooks_place_id_fkey FOREIGN KEY (place_id) REFERENCES public.places(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.place_hooks
    ADD CONSTRAINT place_hooks_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.place_visits
    ADD CONSTRAINT place_visits_place_id_fkey FOREIGN KEY (place_id) REFERENCES public.places(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.place_visits
    ADD CONSTRAINT place_visits_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.placement_state
    ADD CONSTRAINT placement_state_current_place_id_fkey FOREIGN KEY (current_place_id) REFERENCES public.places(id) ON DELETE SET NULL;

ALTER TABLE ONLY public.placement_state
    ADD CONSTRAINT placement_state_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.places
    ADD CONSTRAINT places_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.plans
    ADD CONSTRAINT plans_user_id_users_id_fk FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.reminders
    ADD CONSTRAINT reminders_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.reservations
    ADD CONSTRAINT reservations_group_id_groups_id_fk FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.reservations
    ADD CONSTRAINT reservations_room_id_rooms_id_fk FOREIGN KEY (room_id) REFERENCES public.rooms(id);

ALTER TABLE ONLY public.schedule_entries
    ADD CONSTRAINT schedule_entries_room_id_rooms_id_fk FOREIGN KEY (room_id) REFERENCES public.rooms(id);

ALTER TABLE ONLY public.scheduling_results
    ADD CONSTRAINT scheduling_results_group_id_groups_id_fk FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.scheduling_tasks
    ADD CONSTRAINT scheduling_tasks_group_id_groups_id_fk FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.sessions
    ADD CONSTRAINT sessions_user_id_users_id_fk FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.sprint_changes
    ADD CONSTRAINT sprint_changes_sprint_id_fkey FOREIGN KEY (sprint_id) REFERENCES public.sprints(id);

ALTER TABLE ONLY public.sprint_transfers
    ADD CONSTRAINT sprint_transfers_reverses_id_fkey FOREIGN KEY (reverses_id) REFERENCES public.sprint_transfers(id);

ALTER TABLE ONLY public.sync_logs
    ADD CONSTRAINT sync_logs_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.user_preferences
    ADD CONSTRAINT user_preferences_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id) ON DELETE CASCADE;

ALTER TABLE ONLY public.user_project_roles
    ADD CONSTRAINT user_project_roles_group_id_fkey FOREIGN KEY (group_id) REFERENCES public.groups(id);

ALTER TABLE ONLY public.user_project_roles
    ADD CONSTRAINT user_project_roles_user_id_fkey FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.votes
    ADD CONSTRAINT votes_candidate_id_voting_candidates_id_fk FOREIGN KEY (candidate_id) REFERENCES public.voting_candidates(id);

ALTER TABLE ONLY public.votes
    ADD CONSTRAINT votes_event_id_voting_events_id_fk FOREIGN KEY (event_id) REFERENCES public.voting_events(id);

ALTER TABLE ONLY public.votes
    ADD CONSTRAINT votes_user_id_users_id_fk FOREIGN KEY (user_id) REFERENCES public.users(id);

ALTER TABLE ONLY public.voting_candidates
    ADD CONSTRAINT voting_candidates_event_id_voting_events_id_fk FOREIGN KEY (event_id) REFERENCES public.voting_events(id);

ALTER TABLE ONLY public.voting_events
    ADD CONSTRAINT voting_events_created_by_users_id_fk FOREIGN KEY (created_by) REFERENCES public.users(id);

ALTER TABLE ONLY public.webhook_delivery_logs
    ADD CONSTRAINT webhook_delivery_logs_webhook_id_webhook_endpoints_id_fk FOREIGN KEY (webhook_id) REFERENCES public.webhook_endpoints(id);
