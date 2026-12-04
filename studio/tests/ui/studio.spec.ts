import { test, expect } from "@playwright/test";
import type { Page } from "@playwright/test";
import path from "node:path";
import { createHash } from "node:crypto";
import { promises as fs } from "node:fs";
import { unzipSync } from "fflate";

const saved = (page: Page) =>
  expect(page.getByRole("status")).toHaveText("已保存到本机");
const module = (page: Page, name: string) =>
  page
    .getByRole("navigation", { name: "内容模块" })
    .getByRole("button", { name, exact: true });

async function newProject(page: Page, name: string) {
  await page.goto("/");
  await page.getByRole("button", { name: "新建", exact: true }).click();
  await page.getByLabel("新项目名称", { exact: true }).fill("DEMO · " + name);
  await page.getByRole("button", { name: "创建项目", exact: true }).click();
  await expect(page.getByLabel("项目名称", { exact: true })).toHaveValue(
    "DEMO · " + name,
  );
}

test("纪念日可编辑、保存、重开和另存", async ({ page }) => {
  await newProject(page, "纪念日");
  await page.getByRole("button", { name: "添加日期" }).click();
  await page.getByLabel("纪念日日期").fill("2024-02-29");
  await page.getByRole("button", { name: "保存", exact: true }).click();
  await saved(page);
  await page.reload();
  await expect(page.getByLabel("纪念日日期")).toHaveValue("2024-02-29");
  await page.getByRole("button", { name: "另存为", exact: true }).click();
  await expect(page.getByLabel("项目名称", { exact: true })).toHaveValue(
    "DEMO · 纪念日 · 副本",
  );
});

test("中文长信、称呼与落款能自动保存和重开", async ({ page }) => {
  await newProject(page, "长信");
  await module(page, "私人情书").click();
  await page.getByRole("button", { name: "写一封信" }).click();
  const body = "普通的日子也值得收藏".repeat(300) + "\n全文结束";
  await page.getByLabel("信件标题").fill("测试长信");
  await page.getByLabel("称呼").fill("读信人");
  await page.getByLabel("信件正文").fill(body);
  await page.getByLabel("落款").fill("测试署名");
  await expect(page.locator(".paper-body")).toHaveText(body);
  await saved(page);
  await page.reload();
  await module(page, "私人情书").click();
  await expect(page.getByLabel("信件正文")).toHaveValue(body);
  await expect(page.getByLabel("称呼")).toHaveValue("读信人");
  await expect(page.getByLabel("落款")).toHaveValue("测试署名");
});

test("真实照片导入、封面与拖动排序、移除", async ({ page }) => {
  await newProject(page, "相册");
  await module(page, "相册").click();
  await page
    .getByLabel("选择本地照片文件")
    .setInputFiles([
      path.resolve("../content/v5-sample/lake.jpg"),
      path.resolve("../content/v5-sample/flowers.jpg"),
    ]);
  await expect(page.locator(".photo-card")).toHaveCount(2);
  await page.getByLabel("照片标题").fill("公开测试照片");
  await page.getByRole("button", { name: "设为封面", exact: true }).click();
  await page
    .locator(".photo-card")
    .nth(1)
    .dragTo(page.locator(".photo-card").nth(0));
  await expect(page.locator(".photo-card").nth(0)).toContainText(
    "公开测试照片",
  );
  await saved(page);
  await page.reload();
  await module(page, "相册").click();
  await expect(page.locator(".photo-card").nth(0)).toContainText(
    "公开测试照片",
  );
  await page.getByRole("button", { name: "删除照片", exact: true }).click();
  await page.getByRole("button", { name: "确认删除" }).click();
  await expect(page.locator(".photo-card")).toHaveCount(1);
});

test("默认中文提醒输入、修改、删除并持久化", async ({ page }) => {
  await newProject(page, "提醒");
  await module(page, "默认提醒").click();
  await page.getByRole("button", { name: "添加提醒" }).click();
  await page.getByLabel("提醒标题").fill("每日喝水");
  await page.getByLabel("提醒日期").fill("2027-01-03");
  await page.getByLabel("提醒时间").fill("23:59");
  await page.getByLabel("重复方式").selectOption("daily");
  await saved(page);
  await page.reload();
  await module(page, "默认提醒").click();
  await expect(page.getByLabel("提醒标题")).toHaveValue("每日喝水");
  await expect(page.getByLabel("提醒时间")).toHaveValue("23:59");
  await expect(page.getByLabel("重复方式")).toHaveValue("daily");
  await page.getByRole("button", { name: "删除提醒" }).click();
  await page.getByRole("button", { name: "确认删除" }).click();
  await expect(page.getByLabel("提醒标题")).toHaveCount(0);
});

test("内容包下载并重新导入，损坏包不覆盖项目", async ({ page }, info) => {
  await newProject(page, "内容包");
  await page.getByRole("button", { name: "添加日期" }).click();
  await page.getByLabel("纪念日日期").fill("2026-11-28");
  await module(page, "设备导出").click();
  const downloaded = page.waitForEvent("download");
  await page.getByRole("button", { name: "下载 .lwpack" }).click();
  const file = info.outputPath("roundtrip.lwpack");
  await (await downloaded).saveAs(file);
  await page.getByLabel("导入内容包文件").setInputFiles(file);
  await expect(page.locator(".toast")).toContainText("完整导入");
  await module(page, "纪念日").click();
  await expect(page.getByLabel("纪念日日期")).toHaveValue("2026-11-28");
  await page.getByLabel("导入内容包文件").setInputFiles({
    name: "broken.lwpack",
    mimeType: "application/zip",
    buffer: Buffer.from("damaged"),
  });
  await expect(page.locator(".toast")).toContainText("大小无效");
  await expect(page.getByLabel("纪念日日期")).toHaveValue("2026-11-28");
});

test("Studio 导出设备 ZIP，包含真实 LWPH、长信、提醒与字库", async ({
  page,
}, info) => {
  await newProject(page, "设备导出");
  await page.getByRole("button", { name: "添加日期" }).click();
  await page.getByLabel("纪念日日期").fill("2024-10-25");
  await module(page, "相册").click();
  await page
    .getByLabel("选择本地照片文件")
    .setInputFiles([
      path.resolve("../content/v5-sample/lake.jpg"),
      path.resolve("../content/v5-sample/flowers.jpg"),
    ]);
  await expect(page.locator(".photo-card")).toHaveCount(2);
  await module(page, "私人情书").click();
  await page.getByRole("button", { name: "写一封信" }).click();
  await page
    .getByLabel("信件正文")
    .fill("普通的日子也值得收藏".repeat(301) + "\n\n汨罗。全文结束 · 验收标记");
  await module(page, "默认提醒").click();
  await page.getByRole("button", { name: "添加提醒" }).click();
  await page.getByLabel("提醒标题").fill("给花浇水（示例）");
  await page.getByLabel("提醒日期").fill("2026-11-28");
  await page.getByLabel("提醒时间").fill("20:30");
  await page.getByLabel("重复方式").selectOption("daily");
  await module(page, "设备导出").click();
  const downloaded = page.waitForEvent("download");
  await page
    .getByRole("button", { name: "导出设备 SD 卡目录", exact: true })
    .click();
  const file = info.outputPath("littleworld-sd.zip");
  await (await downloaded).saveAs(file);
  const entries = unzipSync(await fs.readFile(file));
  const index = Buffer.from(entries["littleworld/content.lwcx"]).toString(
    "utf-8",
  );
  expect(index).toContain("content_version=2");
  expect(index).toContain("全文结束 · 验收标记");
  expect(index).toContain("repeat=daily");
  expect(index.match(/[\u4e00-\u9fff]/g)!.length).toBeGreaterThan(3000);
  expect(entries["littleworld/content-font.bin"].length).toBeGreaterThan(0);
  expect(createHash("sha256").update(entries["littleworld/ime.ttf"]).digest("hex")).toBe(
    "0d61d6394349c3381c8a37bd86466fd1d3b66f0d9b8a616dcce101d969042343",
  );
  expect(entries["littleworld/OFL-WenKai.txt"].length).toBeGreaterThan(0);
  expect(
    Object.keys(entries).filter((name) => name.endsWith(".lwph")),
  ).toHaveLength(2);
  for (const [name, bytes] of Object.entries(entries)) {
    if (!name.endsWith(".lwph")) continue;
    const image = Buffer.from(bytes);
    expect(image.subarray(0, 8).toString("ascii")).toBe("LWPH0001");
    expect(image.length).toBe(
      12 + image.readUInt16LE(8) * image.readUInt16LE(10) * 2,
    );
  }
});

test("备份恢复创建项目副本", async ({ page }) => {
  await newProject(page, "备份");
  await page.getByRole("button", { name: "添加日期" }).click();
  await saved(page);
  await page.getByLabel("纪念日日期").fill("2024-02-29");
  await saved(page);
  await module(page, "设备导出").click();
  await page.getByRole("button", { name: "备份与恢复", exact: true }).click();
  await page
    .getByRole("button", { name: "恢复副本", exact: true })
    .first()
    .click();
  await expect(page.getByLabel("项目名称", { exact: true })).toHaveValue(
    /恢复$/,
  );
});

test("七个编辑页面、窄屏布局和离线请求", async ({ page }) => {
  const external: string[] = [];
  page.on("request", (request) => {
    if (
      !request.url().startsWith("http://127.0.0.1:4317") &&
      !request.url().startsWith("data:")
    )
      external.push(request.url());
  });
  await newProject(page, "离线");
  const nav = page.getByRole("navigation", { name: "内容模块" });
  await expect(nav.getByRole("button")).toHaveCount(7);
  for (const name of [
    "首次礼物与房间",
    "纪念日",
    "私人情书",
    "相册",
    "回忆录",
    "默认提醒",
    "设备导出",
  ])
    await module(page, name).click();
  await page.setViewportSize({ width: 760, height: 900 });
  await expect(page.locator("body")).toHaveJSProperty("scrollWidth", 760);
  expect(external).toEqual([]);
});
test("V5.1 制作首次礼物、回忆录和无时间待办，导出可还原的内容", async ({
  page,
}, info) => {
  await newProject(page, "V5.1 小家");
  await page.getByRole("button", { name: "添加日期" }).click();
  await page.getByLabel("纪念日日期").fill("2024-10-25");
  await module(page, "相册").click();
  await page
    .getByLabel("选择本地照片文件")
    .setInputFiles([
      path.resolve("../content/v5-sample/lake.jpg"),
      path.resolve("../content/v5-sample/flowers.jpg"),
    ]);
  await expect(page.locator(".photo-card")).toHaveCount(2);
  await page.getByLabel("照片标题").fill("花瓶（示例）");
  await page.getByLabel("照片日期").fill("2026-11-28");
  await page.getByLabel("照片回忆文字").fill("测试样例：窗光落进花瓶。");

  await module(page, "首次礼物与房间").click();
  await page.getByLabel("开启首次礼物流程").check();
  await page
    .getByLabel("欢迎语")
    .fill("欢迎来到我们的小家。\n这是首次礼物的测试文字。");
  await page.getByLabel("添加精选照片").selectOption({ label: "lake" });
  await page.getByLabel("添加精选照片").selectOption({ label: "花瓶（示例）" });
  await page.getByRole("button", { name: "上移精选照片" }).last().click();
  await expect(page.locator(".gift-order li").first()).toContainText(
    "花瓶（示例）",
  );
  await page.getByLabel("房间主题").selectOption("warm");
  await page.getByLabel("照片轮播").selectOption("15");
  await page.getByLabel("默认亮度").press("End");
  await page.getByLabel("夜间开始时间").fill("22:45");
  await page.getByLabel("自动进入夜间").check();
  await page.getByLabel("首次礼物音乐").check();
  await page.getByLabel("读信音乐").check();
  await page.getByLabel("触摸提示音").check();

  await module(page, "回忆录").click();
  await page.getByRole("button", { name: "新建回忆" }).click();
  await page.getByLabel("回忆标题").fill("回忆录验收样例");
  await page.getByLabel("回忆日期").fill("2026-11-28");
  await page
    .getByLabel("回忆正文")
    .fill("这是公开的验收文字，与真实经历无关。");
  await page.getByLabel("关联相册照片").selectOption({ label: "lake" });

  await module(page, "私人情书").click();
  await page.getByRole("button", { name: "写一封信" }).click();
  await page
    .getByLabel("信件正文")
    .fill("普通的日子也值得收藏".repeat(301) + "\n\n汨罗。全文结束 · 验收标记");
  await module(page, "默认提醒").click();
  await page.getByRole("button", { name: "添加提醒" }).click();
  await page.getByLabel("提醒标题").fill("给花浇水（示例）");
  await page.getByLabel("提醒日期").fill("2026-11-28");
  await page.getByLabel("提醒时间").fill("20:30");
  await page.getByLabel("重复方式").selectOption("daily");
  await page.getByRole("button", { name: "添加提醒" }).click();
  await page.getByLabel("提醒标题").last().fill("整理书桌（示例）");
  await page.getByLabel("重复方式").last().selectOption("todo");
  await expect(page.getByLabel("提醒日期")).toHaveCount(1);

  await module(page, "设备导出").click();
  const packDownload = page.waitForEvent("download");
  await page.getByRole("button", { name: "下载 .lwpack" }).click();
  const studioPack = info.outputPath("our-home.lwpack");
  await (await packDownload).saveAs(studioPack);
  const deviceDownload = page.waitForEvent("download");
  await page
    .getByRole("button", { name: "导出设备 SD 卡目录", exact: true })
    .click();
  const deviceZip = info.outputPath("our-home-sd.zip");
  await (await deviceDownload).saveAs(deviceZip);
  const entries = unzipSync(await fs.readFile(deviceZip));
  const index = Buffer.from(entries["littleworld/content.lwcx"]).toString(
    "utf-8",
  );
  expect(index).toContain("content_version=3");
  expect(index).toContain("gift_photo=1\ngift_photo=0");
  expect(index).toContain("description=测试样例：窗光落进花瓶。");
  expect(index).toContain("[memory]\ndate=2026-11-28\ntitle=回忆录验收样例");
  expect(index).toContain("title=整理书桌（示例）\nrepeat=todo");
  expect(index).toContain("theme=warm\nbrightness=100");
  expect(index).toContain("night_start=22:45\nnight_auto=1");
  expect(index).toContain(
    "gift_music=1\nletter_music=1\nambient_music=0\ntouch_sound=1",
  );
  expect(index.match(/[\u4e00-\u9fff]/g)!.length).toBeGreaterThan(3000);
  expect(entries["littleworld/content-font.bin"].length).toBeGreaterThan(0);

  await page.getByLabel("导入内容包文件").setInputFiles(studioPack);
  await expect(page.locator(".toast")).toContainText("完整导入");
  await module(page, "首次礼物与房间").click();
  await expect(page.getByLabel("欢迎语")).toHaveValue(/欢迎来到我们的小家/);
  await expect(page.locator(".gift-order li").first()).toContainText(
    "花瓶（示例）",
  );
  await module(page, "默认提醒").click();
  await expect(page.getByLabel("重复方式").last()).toHaveValue("todo");
});
