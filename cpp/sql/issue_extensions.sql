CREATE TABLE IF NOT EXISTS issue_links (
    id text PRIMARY KEY,
    from_type text NOT NULL,
    from_id text NOT NULL,
    to_type text NOT NULL,
    to_id text NOT NULL,
    link_type text NOT NULL,
    created_by text NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    created_at timestamp NOT NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS uniq_link ON issue_links(from_type, from_id, to_type, to_id, link_type);
CREATE INDEX IF NOT EXISTS idx_link_to ON issue_links(to_type, to_id);

CREATE TABLE IF NOT EXISTS comments (
    id text PRIMARY KEY,
    target_type text NOT NULL,
    target_id text NOT NULL,
    author_id text NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    body text NOT NULL,
    reply_to text,
    created_at timestamp NOT NULL,
    updated_at timestamp NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_comment_target ON comments(target_type, target_id, created_at);
CREATE INDEX IF NOT EXISTS idx_comment_author ON comments(author_id);

CREATE TABLE IF NOT EXISTS custom_field_values (
    id text PRIMARY KEY,
    module_id text NOT NULL,
    field_id text NOT NULL,
    target_type text NOT NULL,
    target_id text NOT NULL,
    value jsonb,
    updated_at timestamp NOT NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS uniq_cfv ON custom_field_values(module_id, field_id, target_type, target_id);
CREATE INDEX IF NOT EXISTS idx_cfv_target ON custom_field_values(target_type, target_id);
