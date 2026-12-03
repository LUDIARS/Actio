export interface Mysql2LockResolution {
  declaredRange?: string;
  lockedRange?: string;
  version?: string;
}

export default {
  post({ declaredRange, lockedRange, version }: Mysql2LockResolution): true | string {
    if (declaredRange !== "^3.20.0" || lockedRange !== declaredRange) {
      return "mysql2 must retain its declared dependency range in the lockfile";
    }
    const stableVersion = /^3\.(0|[1-9]\d*)\.(0|[1-9]\d*)$/.exec(version ?? "");
    if (!stableVersion || Number(stableVersion[1]) < 25) {
      return "mysql2 must resolve to a stable 3.x release at or above 3.25.0";
    }
    return true;
  },
};
