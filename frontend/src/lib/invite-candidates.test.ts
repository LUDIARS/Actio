import { describe, expect, it } from "vitest";
import { candidateLabel, filterInviteCandidates } from "./invite-candidates";

const named = { id: "u-1", name: "Aoi", email: "aoi@example.test" };
const bare = { id: "u-2" };
const ids = (search: string, members: string[] = []) =>
  filterInviteCandidates([named, bare], new Set(members), search).map((user) => user.id);

describe("invite candidates", () => {
  it("searches without failing when the server sends only an id", () => {
    expect(ids("a")).toEqual(["u-1"]);
    expect(ids("U-2")).toEqual(["u-2"]);
    expect(ids("none")).toEqual([]);
  });

  it("shows everyone but the members when nothing is typed", () => {
    expect(ids("")).toEqual(["u-1", "u-2"]);
    expect(ids(" ", ["u-1"])).toEqual(["u-2"]);
  });

  it("labels a person by name, then email, then id", () => {
    expect(candidateLabel(named)).toBe("Aoi");
    expect(candidateLabel({ id: "u-3", name: "", email: "x@example.test" })).toBe("x@example.test");
    expect(candidateLabel(bare)).toBe("u-2");
  });
});
