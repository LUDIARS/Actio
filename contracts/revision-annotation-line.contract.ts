type Annotation = { kind: string; note?: unknown };
const KNOWN = ["select", "pen", "layout"];

export default {
  post(result: string, annotation: Annotation, index: number): true | string {
    if (!result.startsWith(`${index + 1}. `) || result.includes("\n")) return "one numbered line per annotation";
    if (KNOWN.includes(annotation.kind)) return true;
    const note = typeof annotation.note === "string" ? annotation.note.replace(/\s+/g, " ").trim() : "";
    const kind = annotation.kind.replace(/\s+/g, " ").trim();
    return result.startsWith(`${index + 1}. [${kind}]`) && (note === "" || result.includes(note.slice(0, 20)))
      || "an unknown annotation kind shows only its kind name and note";
  },
};
