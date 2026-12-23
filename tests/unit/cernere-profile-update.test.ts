import { Hono } from "hono";
import { afterAll, beforeAll, beforeEach, describe, expect, it, vi } from "vitest";

interface ModuleRequest {
  type: string;
  request_id: string;
  module: string;
  action: string;
  payload: Record<string, unknown>;
}

const sent = vi.hoisted((): string[] => []);

/** Cernere の代わりに、送られた電文を記録して受け取った内容をそのまま返す WebSocket */
vi.mock("ws", async () => {
  const { EventEmitter } = await import("node:events");
  class FakeWebSocket extends EventEmitter {
    static readonly OPEN = 1;
    readyState = 0;

    constructor() {
      super();
      setImmediate(() => {
        this.readyState = FakeWebSocket.OPEN;
        this.emit("open");
      });
    }

    send(raw: string): void {
      sent.push(raw);
      const message = JSON.parse(raw) as ModuleRequest;
      setImmediate(() => this.emit("message", JSON.stringify({
        type: "module_response",
        request_id: message.request_id,
        payload: { id: message.payload.userId, ...message.payload },
      })));
    }

    close(): void {}
    pong(): void {}
  }
  return { WebSocket: FakeWebSocket };
});

vi.mock("../../src/middleware/getUserId.js", () => ({
  getUserId: () => "caller",
  getUserRole: () => "general",
}));

const app = new Hono();

beforeAll(async () => {
  vi.stubEnv("CERNERE_URL", "http://cernere.test");
  vi.stubEnv("CERNERE_PROJECT_CLIENT_ID", "test-client");
  vi.stubEnv("CERNERE_PROJECT_CLIENT_SECRET", "test-value");
  vi.stubGlobal("fetch", vi.fn(async () => Response.json({ accessToken: "test-token" })));
  const { profileRoutes } = await import("../../modules/profile/routes.js");
  app.route("/api/profile", profileRoutes);
});

afterAll(() => {
  vi.unstubAllGlobals();
  vi.unstubAllEnvs();
});

beforeEach(() => {
  sent.length = 0;
});

async function putProfile(body: Record<string, unknown>): Promise<{ status: number; message: ModuleRequest }> {
  const response = await app.request("/api/profile/me", {
    method: "PUT",
    headers: { "content-type": "application/json" },
    body: JSON.stringify(body),
  });
  expect(sent).toHaveLength(1);
  return { status: response.status, message: JSON.parse(sent[0]) as ModuleRequest };
}

describe("PUT /api/profile/me", () => {
  it("sends the profile fields to Cernere with the signed-in user's id", async () => {
    const { status, message } = await putProfile({ displayName: "Caller", bio: "hello" });
    expect(status).toBe(200);
    expect(message).toMatchObject({ type: "module_request", module: "profile", action: "update" });
    expect(message.payload).toEqual({ userId: "caller", displayName: "Caller", bio: "hello" });
  });

  it("keeps the signed-in user's id when the body also has a userId", async () => {
    const { status, message } = await putProfile({ userId: "someone-else", displayName: "Caller" });
    expect(status).toBe(200);
    expect(message.payload).toEqual({ userId: "caller", displayName: "Caller" });
  });
});
