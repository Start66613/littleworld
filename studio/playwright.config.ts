import { defineConfig } from "@playwright/test";

export default defineConfig({
  testDir: "./tests/ui",
  fullyParallel: false,
  workers: 1,
  timeout: 30000,
  reporter: [["list"]],
  use: {
    baseURL: "http://127.0.0.1:4317",
    // CI installs Playwright's lockfile-matched Chromium; keep the existing
    // Microsoft Edge launcher for local runs unless Chromium is requested.
    ...(process.env.LW_STUDIO_TEST_BROWSER === "chromium"
      ? { browserName: "chromium" as const }
      : { channel: "msedge" }),
    headless: true,
    viewport: { width: 1600, height: 1000 },
    acceptDownloads: true,
  },
  webServer: {
    command: "node server/index.ts",
    url: "http://127.0.0.1:4317",
    reuseExistingServer: false,
    env: { LW_STUDIO_DATA: "private/e2e-projects" },
  },
});
