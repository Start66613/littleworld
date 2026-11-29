import { useRef, useState } from "react";
import {
  ImagePlus,
  GripVertical,
  Star,
  Download,
  Upload,
  RotateCcw,
} from "lucide-react";
import type { Home, Project, Snapshot } from "../shared/model.ts";
import {
  defaultHome,
  LIMITS,
  moveItem,
  photoIntervals,
  removePhoto,
} from "../shared/model.ts";
import { localToday } from "../shared/date.ts";
import { Button, Field, Empty, Add, ItemActions } from "./components.tsx";
import { imageUrl, preparePhoto, sizeLabel } from "./media.ts";
export type Change = (
  edit: (p: Project) => void,
  media?: Record<string, string>,
) => void;
type Props = {
  snapshot: Snapshot;
  selected: string | number | null;
  select: (id: string | number) => void;
  change: Change;
  report: (message: string) => void;
  confirmDelete: (name: string, action: () => void) => void;
};
const id = () => crypto.randomUUID();
const dateInputProps = { min: "1970-01-01", max: "2200-12-31" };

export function AnniversaryEditor({ snapshot, change, confirmDelete }: Props) {
  const items = snapshot.project.anniversary;
  const entry = items[0];
  return (
    <>
      <ModuleTitle
        title="纪念日"
        description="设置在一起的第一天，相框会自动计算相伴天数。"
      />
      {entry ? (
        <section className="edit-card">
          {items.length > 1 && (
            <p>旧项目有 {items.length} 个日期。请只保留要显示的日期。</p>
          )}
          <Field label="纪念日日期">
            <input
              aria-label="纪念日日期"
              type="date"
              {...dateInputProps}
              value={entry.date}
              onChange={(e) => {
                if (e.target.value)
                  change((p) => {
                    p.anniversary[0].date = e.target.value;
                  });
              }}
            />
          </Field>
          <Button
            kind="danger"
            onClick={() =>
              confirmDelete("纪念日", () =>
                change((p) => {
                  p.anniversary.shift();
                }),
              )
            }
          >
            删除当前日期
          </Button>
        </section>
      ) : (
        <Add
          onClick={() =>
            change((p) => {
              p.anniversary.push({
                id: id(),
                title: "纪念日",
                date: localToday(),
                description: "",
              });
            })
          }
        >
          添加日期
        </Add>
      )}
    </>
  );
}

export function LettersEditor({
  snapshot,
  selected,
  select,
  change,
  confirmDelete,
}: Props) {
  const letters = snapshot.project.letters;
  const entry = letters.find((item) => item.id === selected) ?? letters[0];
  const bytes = new TextEncoder().encode(entry?.body ?? "").length;
  const set = (
    key: "title" | "greeting" | "body" | "signature" | "date",
    value: string,
  ) =>
    change((project) => {
      const letter = project.letters.find((item) => item.id === entry?.id);
      if (letter) letter[key] = value;
    });
  return (
    <>
      <ModuleTitle
        title="私人情书"
        description="写下想交给她的话。相框上的信可以反复打开。"
      />
      {letters.length > 1 && (
        <Field label="旧项目信件">
          <select value={entry?.id} onChange={(e) => select(e.target.value)}>
            {letters.map((item) => (
              <option key={item.id} value={item.id}>
                {item.title}
              </option>
            ))}
          </select>
          <small>设备只显示一封信。请删除多余信件后再导出设备目录。</small>
        </Field>
      )}
      {entry ? (
        <section className="edit-card">
          <div className="form-grid">
            <Field label="信件标题">
              <input
                value={entry.title}
                maxLength={80}
                onChange={(e) => set("title", e.target.value)}
              />
            </Field>
            <Field label="写信日期">
              <input
                type="date"
                {...dateInputProps}
                value={entry.date}
                onChange={(e) => {
                  if (e.target.value) set("date", e.target.value);
                }}
              />
            </Field>
          </div>
          <Field label="称呼">
            <input
              value={entry.greeting ?? entry.subtitle}
              maxLength={128}
              onChange={(e) => set("greeting", e.target.value)}
            />
          </Field>
          <Field label="信件正文">
            <textarea
              value={entry.body}
              rows={12}
              maxLength={20000}
              onChange={(e) => set("body", e.target.value)}
            />
          </Field>
          <p className={bytes > 12288 ? "notice" : "muted"}>
            {bytes.toLocaleString()} / 12,288 UTF-8 字节
          </p>
          <Field label="落款">
            <input
              value={entry.signature ?? ""}
              maxLength={128}
              onChange={(e) => set("signature", e.target.value)}
            />
          </Field>
          <Button
            kind="danger"
            onClick={() =>
              confirmDelete(entry.title, () =>
                change((p) => {
                  p.letters = p.letters.filter((item) => item.id !== entry.id);
                }),
              )
            }
          >
            删除信件
          </Button>
        </section>
      ) : (
        <Add
          onClick={() =>
            change((p) => {
              p.letters.push({
                id: id(),
                type: "letter",
                date: localToday(),
                unlockDate: null,
                title: "给你的一封信",
                subtitle: "",
                body: "",
                greeting: "",
                signature: "",
              });
            })
          }
        >
          写一封信
        </Add>
      )}
    </>
  );
}

export function HomeEditor({ snapshot, change }: Props) {
  const photos = snapshot.project.album.photos;
  const home = snapshot.project.home ?? defaultHome();
  const remaining = photos.filter(({ id }) => !home.giftPhotoIds.includes(id));
  function set<Key extends keyof Home>(key: Key, value: Home[Key]) {
    change((p) => {
      (p.home ??= defaultHome())[key] = value;
    });
  }

  return (
    <>
      <ModuleTitle
        title="首次礼物与房间"
        description="安排第一次开机的欢迎语与精选照片，设置小家的初始状态。"
      />
      <section className="edit-card">
        <header>
          <h3>第一次打开</h3>
        </header>
        <Field label="开启首次礼物流程">
          <input
            type="checkbox"
            checked={home.giftEnabled}
            onChange={(e) => set("giftEnabled", e.target.checked)}
          />
        </Field>
        <Field label="欢迎语" hint="最多 512 UTF-8 字节，约 170 个中文字符。">
          <textarea
            rows={3}
            maxLength={512}
            value={home.welcome}
            onChange={(e) => set("welcome", e.target.value)}
          />
        </Field>
        <Field label="添加精选照片">
          <select
            value=""
            disabled={home.giftPhotoIds.length >= 32 || remaining.length === 0}
            onChange={(e) => {
              if (e.target.value)
                set("giftPhotoIds", [...home.giftPhotoIds, e.target.value]);
            }}
          >
            <option value="">从相册选择</option>
            {remaining.map((photo, index) => (
              <option key={photo.id} value={photo.id}>
                {photo.title || "照片 " + (index + 1)}
              </option>
            ))}
          </select>
        </Field>
        {home.giftPhotoIds.length > 0 && (
          <ol className="gift-order">
            {home.giftPhotoIds.map((id, index) => {
              const photo = photos.find((item) => item.id === id)!;
              return (
                <li key={id}>
                  <span>{photo.title || "未命名照片"}</span>
                  <ItemActions
                    label="精选照片"
                    index={index}
                    count={home.giftPhotoIds.length}
                    onMove={(from, to) =>
                      set("giftPhotoIds", moveItem(home.giftPhotoIds, from, to))
                    }
                    onDelete={() =>
                      set(
                        "giftPhotoIds",
                        home.giftPhotoIds.filter((item) => item !== id),
                      )
                    }
                  />
                </li>
              );
            })}
          </ol>
        )}
        <p className="muted">照片日期与回忆文字可在「相册」编辑。</p>
      </section>

      <section className="edit-card">
        <header>
          <h3>房间默认设置</h3>
        </header>
        <div className="form-grid">
          <Field label="房间主题">
            <select
              value={home.theme}
              onChange={(e) => set("theme", e.target.value as Home["theme"])}
            >
              <option value="auto">随昼夜变化</option>
              <option value="warm">偏暖</option>
              <option value="quiet">柔和</option>
            </select>
          </Field>
          <Field label="照片轮播">
            <select
              value={home.slideshowInterval}
              onChange={(e) => {
                const interval = photoIntervals.find(
                  (choice) => choice === Number(e.target.value),
                );
                if (interval) set("slideshowInterval", interval);
              }}
            >
              {photoIntervals.map((seconds) => (
                <option key={seconds} value={seconds}>
                  {seconds} 秒
                </option>
              ))}
            </select>
          </Field>
          <Field label="默认亮度">
            <input
              type="range"
              min={10}
              max={100}
              step={1}
              value={home.brightness}
              onChange={(e) => set("brightness", Number(e.target.value))}
            />
            <output>{home.brightness}%</output>
          </Field>
          <Field label="夜间开始时间">
            <input
              type="time"
              value={home.nightStart}
              onChange={(e) => {
                if (e.target.value) set("nightStart", e.target.value);
              }}
            />
          </Field>
        </div>
        <div className="home-toggles">
          <Field label="自动进入夜间">
            <input
              type="checkbox"
              checked={home.nightAuto}
              onChange={(e) => set("nightAuto", e.target.checked)}
            />
          </Field>
          <Field label="夜间显示照片">
            <input
              type="checkbox"
              checked={home.nightPhoto}
              onChange={(e) => set("nightPhoto", e.target.checked)}
            />
          </Field>
        </div>
      </section>

      <section className="edit-card">
        <header>
          <h3>音乐与触摸音</h3>
        </header>
        <div className="home-toggles">
          {(
            [
              ["giftMusic", "首次礼物音乐"],
              ["letterMusic", "读信音乐"],
              ["ambientMusic", "日常背景音乐"],
              ["touchSound", "触摸提示音"],
            ] as const
          ).map(([key, label]) => (
            <Field key={key} label={label}>
              <input
                type="checkbox"
                checked={home[key]}
                onChange={(e) => set(key, e.target.checked)}
              />
            </Field>
          ))}
        </div>
      </section>
    </>
  );
}

type Memory = Project["memories"][number];

export function MemoriesEditor({
  snapshot,
  selected,
  select,
  change,
  confirmDelete,
}: Props) {
  const { memories, album } = snapshot.project;
  const entry = memories.find(({ id }) => id === selected) ?? memories[0];
  function set<Key extends keyof Memory>(key: Key, value: Memory[Key]) {
    change((p) => {
      const memory = p.memories.find(({ id }) => id === entry?.id);
      if (memory) memory[key] = value;
    });
  }
  return (
    <>
      <ModuleTitle
        title="回忆录"
        description="把重要的日期、照片与当时想说的话留在小家的书里。"
      />
      <Add
        disabled={memories.length >= 300}
        onClick={() => {
          const key = id();
          change((p) => {
            p.memories.push({
              id: key,
              date: localToday(),
              title: "",
              body: "",
              photoId: null,
              tags: [],
              visible: true,
            });
          });
          select(key);
        }}
      >
        新建回忆
      </Add>
      {entry && (
        <section className="edit-card">
          <Field label="选择回忆">
            <select value={entry.id} onChange={(e) => select(e.target.value)}>
              {memories.map((item, index) => (
                <option key={item.id} value={item.id}>
                  {item.title || "回忆 " + (index + 1)}
                </option>
              ))}
            </select>
          </Field>
          <div className="form-grid">
            <Field label="回忆标题">
              <input
                value={entry.title}
                maxLength={80}
                onChange={(e) => set("title", e.target.value)}
              />
            </Field>
            <Field label="回忆日期">
              <input
                type="date"
                {...dateInputProps}
                value={entry.date}
                onChange={(e) => {
                  if (e.target.value) set("date", e.target.value);
                }}
              />
            </Field>
          </div>
          <Field label="关联相册照片">
            <select
              value={entry.photoId ?? ""}
              onChange={(e) => set("photoId", e.target.value || null)}
            >
              <option value="">纯文字</option>
              {album.photos.map((photo, index) => (
                <option key={photo.id} value={photo.id}>
                  {photo.title || "照片 " + (index + 1)}
                </option>
              ))}
            </select>
          </Field>
          <Field
            label="回忆正文"
            hint="设备每篇支持 512 UTF-8 字节，约 170 个中文字符。"
          >
            <textarea
              rows={5}
              value={entry.body}
              maxLength={10000}
              onChange={(e) => set("body", e.target.value)}
            />
          </Field>
          <div className="home-toggles">
            <Field label="随设备导出">
              <input
                type="checkbox"
                checked={entry.visible}
                onChange={(e) => set("visible", e.target.checked)}
              />
            </Field>
          </div>
          <Button
            kind="danger"
            onClick={() =>
              confirmDelete(entry.title || "回忆", () =>
                change((p) => {
                  p.memories = p.memories.filter(({ id }) => id !== entry.id);
                }),
              )
            }
          >
            删除回忆
          </Button>
        </section>
      )}
    </>
  );
}

type Reminder = NonNullable<Project["reminders"]>[number];

export function RemindersEditor({ snapshot, change, confirmDelete }: Props) {
  const items = snapshot.project.reminders ?? [];
  function set<Key extends keyof Reminder>(
    reminder: Reminder,
    key: Key,
    value: Reminder[Key],
  ) {
    change((p) => {
      const entry = p.reminders?.find(({ id }) => id === reminder.id);
      if (entry) entry[key] = value;
    });
  }
  return (
    <>
      <ModuleTitle
        title="默认提醒"
        description="设备还没有任务记录时读取这里的待办与提醒，以后可直接在设备上修改。"
      />
      <Add
        disabled={items.length >= 16}
        onClick={() =>
          change((p) => {
            (p.reminders ??= []).push({
              id: id(),
              title: "",
              date: localToday(),
              time: "09:00",
              repeat: "once",
            });
          })
        }
      >
        添加提醒
      </Add>
      {items.map((entry) => (
        <section className="edit-card" key={entry.id}>
          <Field label="提醒标题">
            <input
              value={entry.title}
              maxLength={95}
              onChange={(e) => set(entry, "title", e.target.value)}
            />
          </Field>
          <Field label="重复方式">
            <select
              value={entry.repeat}
              onChange={(e) => {
                const mode = e.target.value as Reminder["repeat"];
                change((p) => {
                  const item = p.reminders?.find(({ id }) => id === entry.id);
                  if (!item) return;
                  item.repeat = mode;
                  item.date =
                    mode === "todo" ? null : (item.date ?? localToday());
                  item.time = mode === "todo" ? null : (item.time ?? "09:00");
                });
              }}
            >
              <option value="once">单次</option>
              <option value="daily">每天</option>
              <option value="todo">待办（无需时间）</option>
            </select>
          </Field>
          {entry.repeat !== "todo" && (
            <div className="form-grid">
              <Field label="提醒日期">
                <input
                  type="date"
                  {...dateInputProps}
                  value={entry.date ?? ""}
                  onChange={(e) => {
                    if (e.target.value) set(entry, "date", e.target.value);
                  }}
                />
              </Field>
              <Field label="提醒时间">
                <input
                  type="time"
                  value={entry.time ?? ""}
                  onChange={(e) => {
                    if (e.target.value) set(entry, "time", e.target.value);
                  }}
                />
              </Field>
            </div>
          )}
          <Button
            kind="danger"
            onClick={() =>
              confirmDelete(entry.title || "提醒", () =>
                change((p) => {
                  p.reminders = p.reminders?.filter(
                    ({ id }) => id !== entry.id,
                  );
                }),
              )
            }
          >
            删除提醒
          </Button>
        </section>
      ))}
    </>
  );
}
export function AlbumEditor({
  snapshot,
  selected,
  select,
  change,
  report,
  confirmDelete,
}: Props) {
  const fileRef = useRef<HTMLInputElement>(null),
    [busy, setBusy] = useState(false),
    [dragged, setDragged] = useState<number | null>(null),
    p = snapshot.project,
    entry = p.album.photos.find((x) => x.id === selected) ?? p.album.photos[0];
  const addFiles = async (files: File[]) => {
    if (busy) return;
    if (files.length + p.album.photos.length > LIMITS.photos)
      return report("每个项目最多 40 张照片");
    setBusy(true);
    try {
      const prepared: Awaited<ReturnType<typeof preparePhoto>>[] = [];
      for (const file of files) prepared.push(await preparePhoto(file));
      const bytes =
        prepared.flatMap((x) => x.resources).reduce((s, r) => s + r.bytes, 0) +
        p.resources.reduce((s, r) => s + r.bytes, 0);
      if (bytes > LIMITS.totalMedia)
        throw new Error("原图与预览图合计不能超过 40 MiB");
      const media = Object.assign({}, ...prepared.map((x) => x.media));
      change((p) => {
        for (const item of prepared) {
          p.album.photos.push(item.photo);
          p.resources.push(...item.resources);
        }
        if (!p.album.coverId) p.album.coverId = p.album.photos[0]?.id ?? null;
      }, media);
      if (prepared.length) select(prepared.at(-1)!.photo.id);
      report(`已添加 ${prepared.length} 张照片，并在本地生成预览。`);
    } catch (e) {
      report((e as Error).message);
    } finally {
      setBusy(false);
    }
  };
  return (
    <>
      <ModuleTitle
        title="照片管理"
        description="从电脑添加照片，拖动缩略图排序。轮播从封面开始。"
      />
      <div className="section-row">
        <h2>
          我们的相册 <span>{p.album.photos.length} / 40</span>
        </h2>
        <Button
          kind="soft"
          disabled={busy}
          onClick={() => fileRef.current?.click()}
        >
          <ImagePlus size={16} />
          {busy ? "正在处理照片…" : "选择本地照片"}
        </Button>
      </div>
      <input
        hidden
        ref={fileRef}
        type="file"
        accept="image/png,image/jpeg,image/webp"
        multiple
        aria-label="选择本地照片文件"
        onChange={(e) => {
          void addFiles(Array.from(e.target.files ?? []));
          e.target.value = "";
        }}
      />
      <div
        className="photo-drop"
        onDragOver={(e) => {
          e.preventDefault();
        }}
        onDrop={(e) => {
          e.preventDefault();
          if (e.dataTransfer.files.length)
            void addFiles(Array.from(e.dataTransfer.files));
        }}
      >
        <ImagePlus size={24} strokeWidth={1.3} />
        <span>把照片拖到这里，或点击上方选择</span>
        <small>PNG / JPEG / WebP · 每张 ≤ 10 MiB · 总量 ≤ 40 MiB</small>
      </div>
      <div className="photo-grid">
        {p.album.photos.map((photo, index) => (
          <div
            key={photo.id}
            draggable
            onDragStart={(e) => {
              setDragged(index);
              e.dataTransfer.setData("text/plain", String(index));
              e.dataTransfer.effectAllowed = "move";
            }}
            onDragEnd={() => setDragged(null)}
            onDragOver={(e) => e.preventDefault()}
            onDrop={(e) => {
              e.preventDefault();
              e.stopPropagation();
              if (dragged !== null)
                change((p) => {
                  p.album.photos = moveItem(p.album.photos, dragged, index);
                });
              setDragged(null);
            }}
            className={`photo-card ${photo.id === entry?.id ? "selected" : ""}`}
          >
            <button className="photo-select" onClick={() => select(photo.id)}>
              <img src={imageUrl(snapshot, photo.preview)} alt={photo.title} />
              <span>
                <GripVertical size={14} />
                {photo.title || "未命名照片"}
              </span>
            </button>
            {photo.id === p.album.coverId && (
              <span className="cover-badge">
                <Star size={11} />
                封面
              </span>
            )}
          </div>
        ))}
      </div>
      {entry ? (
        <section className="edit-card">
          <header>
            <h3>照片信息</h3>
            <Button
              kind="small"
              onClick={() =>
                change((p) => {
                  p.album.coverId = entry.id;
                })
              }
            >
              <Star size={14} />
              {p.album.coverId === entry.id ? "已设为封面" : "设为封面"}
            </Button>
          </header>
          <Field label="照片标题">
            <input
              aria-label="照片标题"
              value={entry.title}
              maxLength={80}
              onChange={(e) =>
                change((p) => {
                  p.album.photos.find((x) => x.id === entry.id)!.title =
                    e.target.value;
                })
              }
            />
          </Field>
          <Field label="照片日期">
            <input
              type="date"
              {...dateInputProps}
              value={entry.date ?? ""}
              onChange={(e) =>
                change((p) => {
                  p.album.photos.find(({ id }) => id === entry.id)!.date =
                    e.target.value || null;
                })
              }
            />
          </Field>
          <Field
            label="照片回忆文字"
            hint="最多 512 UTF-8 字节，约 170 个中文字符。"
          >
            <textarea
              rows={3}
              maxLength={512}
              value={entry.description ?? ""}
              onChange={(e) =>
                change((p) => {
                  p.album.photos.find(
                    ({ id }) => id === entry.id,
                  )!.description = e.target.value;
                })
              }
            />
          </Field>
          <div className="photo-specs">
            <div>
              <span>原始照片</span>
              <strong>
                {entry.width} × {entry.height}
              </strong>
              <small>
                {sizeLabel(
                  p.resources.find((r) => r.path === entry.original)!.bytes,
                )}{" "}
                · 保留原文件
              </small>
            </div>
            <div>
              <span>设备预览版本</span>
              <strong>
                {entry.previewWidth} × {entry.previewHeight}
              </strong>
              <small>PNG · 浏览器预览</small>
            </div>
            <div>
              <span>预估设备存储</span>
              <strong>{sizeLabel(entry.estimatedRGB565Bytes)}</strong>
              <small>导出设备时生成 .lwph</small>
            </div>
          </div>
          <div className="card-footer">
            <small>拖动缩略图或使用箭头排序。</small>
            <ItemActions
              index={p.album.photos.indexOf(entry)}
              count={p.album.photos.length}
              onMove={(a, b) =>
                change((p) => {
                  p.album.photos = moveItem(p.album.photos, a, b);
                })
              }
              onDelete={() =>
                confirmDelete(entry.title, () =>
                  change((p) => {
                    Object.assign(p, removePhoto(p, entry.id));
                  }),
                )
              }
              label="照片"
            />
          </div>
        </section>
      ) : (
        <Empty
          title="等一张你喜欢的照片"
          description="选择后会生成不超过 1024 × 600 的预览图。"
        />
      )}
    </>
  );
}

export function PackageEditor({
  snapshot,
  onExport,
  onDevice,
  onProjectFile,
  onBackup,
  onImport,
}: {
  snapshot: Snapshot;
  onExport: () => void;
  onDevice: () => void;
  onProjectFile: () => void;
  onBackup: () => void;
  onImport: () => void;
}) {
  const p = snapshot.project;
  return (
    <>
      <ModuleTitle
        title="设备导出"
        description="准备完成后，把设备压缩包解压到 SD 卡根目录。"
      />
      <section className="edit-card">
        <header>
          <h3>{p.name}</h3>
        </header>
        <p>
          {p.album.photos.length} 张照片 · {p.letters.length} 封信 ·{" "}
          {p.reminders?.length ?? 0} 条默认提醒
        </p>
        <div className="action-row">
          <Button kind="primary" onClick={onDevice}>
            <Download size={16} />
            导出设备 SD 卡目录
          </Button>
          <Button onClick={onExport}>
            <Download size={16} />
            下载 .lwpack
          </Button>
        </div>
        <p className="muted">
          设备导出会旋转及转换原图、校验中文字符，并生成 littleworld 文件夹。
          .lwpack 可以在电脑上继续编辑。
        </p>
      </section>
      <section className="edit-card">
        <header>
          <h3>项目备份</h3>
        </header>
        <div className="action-row">
          <Button onClick={onProjectFile}>
            <Download size={16} />
            下载项目文件
          </Button>
          <Button onClick={onImport}>
            <Upload size={16} />
            导入内容包
          </Button>
          <Button onClick={onBackup}>
            <RotateCcw size={16} />
            备份与恢复
          </Button>
        </div>
      </section>
    </>
  );
}

function ModuleTitle({
  title,
  description,
}: {
  title: string;
  description: string;
}) {
  return (
    <header className="module-title">
      <h1>{title}</h1>
      <p>{description}</p>
    </header>
  );
}
