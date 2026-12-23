// 画面のテストの土台。frontend/test.cmake がテストとまとめて 1 つのページにし、ブラウザの中で動かす。
// 使う分だけを持つ (describe、it、expect、vi.fn)。Vitest と同じ名前と意味にしてある。

type Run = () => unknown;
const cases: { name: string; run: Run }[] = [];
const scope: string[] = [];

export function describe(name: string, body: () => void): void {
  scope.push(name);
  body();
  scope.pop();
}

export function it(name: string, run: Run): void {
  cases.push({ name: [...scope, name].join(" > "), run });
}

function show(value: unknown): string {
  return typeof value === "string" ? JSON.stringify(value) : value instanceof Object ? JSON.stringify(value) ?? String(value) : String(value);
}

/** 自分の持つ項目がすべて同じか。undefined の項目は、無いのと同じに扱う。 */
function same(actual: unknown, expected: unknown, partial: boolean): boolean {
  if (Object.is(actual, expected)) return true;
  if (typeof actual !== "object" || typeof expected !== "object" || !actual || !expected) return false;
  if (Array.isArray(actual) !== Array.isArray(expected)) return false;
  if (Array.isArray(actual) && actual.length !== (expected as unknown[]).length) return false;
  const left = actual as Record<string, unknown>, right = expected as Record<string, unknown>;
  const keys = new Set([...Object.keys(right), ...partial ? [] : Object.keys(left)]);
  return [...keys].every((key) => same(left[key], right[key], partial));
}

interface Mock { calls: unknown[][] }
type MockFunction<A extends unknown[], R> = ((...args: A) => R) & { mock: Mock; mockReturnValue(value: R): void };

export const vi = {
  fn<A extends unknown[] = unknown[], R = unknown>(run?: (...args: A) => R): MockFunction<A, R> {
    const mock: Mock = { calls: [] };
    let answer = run;
    return Object.assign((...args: A): R => {
      mock.calls.push(args);
      return answer?.(...args) as R;
    }, { mock, mockReturnValue(value: R) { answer = () => value; } });
  },
};

function matchers(actual: unknown, negated: boolean) {
  const check = (passed: boolean, what: string): void => {
    if (passed === negated) throw new Error(`${show(actual)} ${negated ? "は次に当てはまってはいけない" : "が次に当てはまらない"}: ${what}`);
  };
  const calls = (): number => (actual as { mock: Mock }).mock.calls.length;
  return {
    toBe: (expected: unknown) => check(Object.is(actual, expected), `toBe ${show(expected)}`),
    toEqual: (expected: unknown) => check(same(actual, expected, false), `toEqual ${show(expected)}`),
    toMatchObject: (expected: unknown) => check(same(actual, expected, true), `toMatchObject ${show(expected)}`),
    toBeNull: () => check(actual === null, "toBeNull"),
    toHaveBeenCalled: () => check(calls() > 0, "toHaveBeenCalled"),
    toHaveBeenCalledTimes: (times: number) => check(calls() === times, `toHaveBeenCalledTimes ${times} (実際は ${calls()})`),
  };
}

export function expect(actual: unknown) {
  return { ...matchers(actual, false), not: matchers(actual, true) };
}

/** すべて動かし、結果をページに書く。test.cmake が最後の行を読む。 */
export async function runAll(): Promise<void> {
  const lines: string[] = [];
  let failed = 0;
  for (const { name, run } of cases) {
    try {
      await run();
      lines.push(`ok ${name}`);
    } catch (error) {
      ++failed;
      lines.push(`NG ${name}: ${error instanceof Error ? error.message : String(error)}`);
    }
  }
  const result = document.createElement("pre");
  result.textContent = `${lines.join("\n")}\nresult: ${cases.length - failed} passed, ${failed} failed.`;
  document.body.append(result);
}
