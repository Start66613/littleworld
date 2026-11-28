import { promises as fs } from "node:fs";
import path from "node:path";
import { unpack } from "./package.ts";

try {
  if (process.argv.length !== 3)
    throw new Error("Usage: npm run validate -- file.lwpack");
  const { project } = unpack(await fs.readFile(path.resolve(process.argv[2])));
  console.log(
    JSON.stringify({
      schema: project.schema,
      photos: project.album.photos.length,
      letters: project.letters.length,
      reminders: project.reminders?.length ?? 0,
    }),
  );
} catch (error) {
  console.error((error as Error).message);
  process.exitCode = 1;
}
