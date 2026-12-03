export interface ViteLockResolution {
  vestigiumRange?: string;
  vestigiumVersion?: string;
  vitestRange?: string;
  vitestVersion?: string;
}

export default {
  post(resolution: ViteLockResolution): true | string {
    if (resolution.vestigiumRange !== "6.4.6" || resolution.vestigiumVersion !== resolution.vestigiumRange) {
      return "Vestigium must resolve to the patched Vite 6 release it pins";
    }
    if (resolution.vitestRange !== "^6.0.0 || ^7.0.0 || ^8.0.0" || resolution.vitestVersion !== "8.1.7") {
      return "Vitest must resolve to patched Vite 8.1.7 within its existing range";
    }
    return true;
  },
};
