#!/usr/bin/env node
"use strict";

const fs = require("node:fs");
const cli = require("./fonts/node_modules/lv_font_conv/lib/cli.js");

async function main() {
  const [font, charset, output] = process.argv.slice(2);
  const symbols = fs.readFileSync(charset, "utf8");
  await cli.run([
    "--font", font, "--symbols", symbols, "--size", "22", "--bpp", "2",
    "--format", "bin", "--no-compress", "--no-kerning", "--output", output,
  ]);
}

main().catch((error) => {
  process.stderr.write(error.message + "\n");
  process.exitCode = 1;
});
