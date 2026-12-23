// npm test の posttest と、本社PC の手順書が呼ぶ入り口。中身は check.cmake。
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";

execFileSync("cmake", ["-P", "scripts/check.cmake"], { cwd: fileURLToPath(new URL("../", import.meta.url)), stdio: "inherit", windowsHide: true });
