import { useEffect, useRef, useState } from "react";
import { ImageIcon } from "lucide-react";
import type { Snapshot } from "../shared/model.ts";
import { daysBetween, validDate } from "../shared/date.ts";
import { imageUrl } from "./media.ts";

export type Module =
  | "anniversary"
  | "letters"
  | "reminders"
  | "album"
  | "package"
  | "home"
  | "memories";

export function Preview({
  snapshot,
  module,
  selected,
  date,
}: {
  snapshot: Snapshot;
  module: Module;
  selected: string | number | null;
  date: string;
}) {
  const container = useRef<HTMLDivElement>(null);
  const [scale, setScale] = useState(0.5);
  useEffect(() => {
    const observer = new ResizeObserver((entries) =>
      setScale(entries[0].contentRect.width / 1024),
    );
    if (container.current) observer.observe(container.current);
    return () => observer.disconnect();
  }, []);
  const project = snapshot.project;
  const photo =
    project.album.photos.find((item) => item.id === selected) ??
    project.album.photos.find((item) => item.id === project.album.coverId) ??
    project.album.photos[0];
  const letter =
    project.letters.find((item) => item.id === selected) ?? project.letters[0];
  const first = project.anniversary[0];
  const days =
    first && validDate(first.date) && validDate(date)
      ? daysBetween(first.date, date)
      : null;
  return (
    <div
      className="v5-preview-wrap"
      ref={container}
      style={{ height: 600 * scale }}
    >
      <div className="v5-preview" style={{ transform: "scale(" + scale + ")" }}>
        {module === "letters" && letter ? (
          <article className="v5-preview-letter">
            <h2>{letter.title}</h2>
            <p>{letter.greeting ?? letter.subtitle}</p>
            <p className="paper-body">{letter.body}</p>
            <footer>
              {letter.signature}
              <br />
              {letter.date}
            </footer>
          </article>
        ) : (
          <>
            <div className="v5-preview-photo">
              {photo ? (
                <img
                  src={imageUrl(snapshot, photo.preview)}
                  alt={photo.title}
                />
              ) : (
                <span>
                  <ImageIcon size={48} strokeWidth={1.2} />
                  添加照片后预览
                </span>
              )}
            </div>
            <div className="v5-preview-clock">
              <strong>09:41</strong>
              <p>{date}</p>
              {days !== null && days >= 0 && <p>在一起 {days} 天</p>}
              {module === "reminders" &&
                project.reminders?.slice(0, 2).map((entry) => (
                  <p key={entry.id}>
                    {entry.time}　{entry.title}
                  </p>
                ))}
            </div>
          </>
        )}
      </div>
    </div>
  );
}
