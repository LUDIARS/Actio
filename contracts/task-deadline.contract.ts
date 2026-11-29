export default {
  post(result: Date | null, input: unknown): true | string {
    if (typeof input === "number") {
      const valid = Number.isSafeInteger(input) && input >= -62135596800 && input <= 253402300799;
      return (valid ? result?.getTime() === input * 1000 : result === null)
        || "numeric deadlines must be integral epoch seconds";
    }
    if (typeof input !== "string" || /^[+-]?\d+(?:\.\d+)?$/.test(input.trim())) {
      return result === null || "unsupported deadline inputs must be rejected";
    }
    const seconds = Math.floor(Date.parse(input) / 1000);
    return (seconds >= -62135596800 && seconds <= 253402300799
      ? result?.getTime() === seconds * 1000 : result === null) || "date strings must round-trip at second precision";
  },
};
