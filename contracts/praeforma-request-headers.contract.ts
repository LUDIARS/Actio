export default {
  post(result: Record<string, string>, baseUrl: string, _token: string | undefined, method: string): true | string {
    if (method.toUpperCase() === "GET") return !("Origin" in result) || "reads do not send Origin";
    return result.Origin === new URL(baseUrl).origin || "writes send the PRAEFORMA_URL origin";
  },
};
