// Exports the product data the native client bundles, from the website's
// own sources (web/), into desktop/resources/generated:
//
//   strings.json   the `native` section of web/src/lib/i18n.ts (ru, en, pl)
//   palettes.json  the five palettes of web/src/app/signal.css, resolved
//   fandoms.json   the fandom catalogue (web/src/lib/fandoms.ts) with posters
//   packaging/linux/watch.katsodi.Katsodi.desktop and .metainfo.xml: the
//                  Linux menu entry and AppStream data, their RU/EN/PL texts
//                  from the same `native` strings (linuxDesktop*)
//
//   node desktop/tools/export-resources.mjs          write files
//   node desktop/tools/export-resources.mjs --check  fail if stale
//
// The outputs are committed, so building the client needs no Node.js; the
// website's unit tests run --check so the files cannot drift from the website.
import { existsSync } from "node:fs";
import { mkdir, readFile, rm, writeFile } from "node:fs/promises";
import path from "node:path";
import { pathToFileURL } from "node:url";
import { repoRoot, webImport } from "./web-modules.mjs";

const root = repoRoot;
const out = path.join(root, "desktop/resources/generated");
const { build } = await webImport("esbuild");

async function load(entry) {
  const temporary = path.join(root, `.native-export-${path.basename(entry)}.mjs`);
  await build({
    entryPoints: [path.join(root, entry)],
    outfile: temporary,
    bundle: true,
    format: "esm",
    platform: "neutral",
    logLevel: "silent",
    loader: { ".json": "json" },
  });
  try {
    return await import(pathToFileURL(temporary).href + "?" + Date.now());
  } finally {
    await rm(temporary, { force: true });
  }
}

const placeholders = (text) => [...text.matchAll(/\{(\w+)\}/g)].map((m) => m[1]).sort().join();

export async function exportStrings() {
  const { messages } = await load("web/src/lib/i18n.ts");
  const tables = { ru: messages.ru.native, en: messages.en.native, pl: messages.pl.native };
  const keys = Object.keys(tables.en).sort();
  for (const [locale, table] of Object.entries(tables))
    if (keys.join() !== Object.keys(table).sort().join())
      throw new Error(`native strings: ${locale} and en have different keys`);
  for (const key of keys) {
    for (const [locale, table] of Object.entries(tables)) {
      if (typeof table[key] !== "string" || !table[key].trim())
        throw new Error(`native strings: ${locale}.${key} is not a non-empty string`);
      if (placeholders(table[key]) !== placeholders(tables.en[key]))
        throw new Error(`native strings: placeholders differ for ${locale}.${key}`);
    }
  }
  const sorted = (table) => Object.fromEntries(keys.map((key) => [key, table[key]]));
  return { ru: sorted(tables.ru), en: sorted(tables.en), pl: sorted(tables.pl) };
}

// Exactly these tokens are exported; each must be a hex colour.
const TOKENS = [
  "background", "surface", "surface-elevated", "surface-hover", "foreground",
  "muted-foreground", "border", "border-strong", "primary",
  "primary-foreground", "accent", "focus-ring", "selected", "success",
  "warning", "danger", "info", "overlay", "shadow",
];
const THEMES = ["obsidian", "ember", "aurora", "violet", "paper"];

/**
 * Supported syntax, checked strictly: a rule whose selector list contains
 * `[data-theme="<name>"]`, and inside it `--token: #hex;` declarations.
 * Other palettes start from Obsidian, as the cascade does on the website.
 */
export async function exportPalettes() {
  const css = (await readFile(path.join(root, "web/src/app/signal.css"), "utf8")).replaceAll("\r\n", "\n");
  const blocks = {};
  for (const theme of THEMES) {
    const selector = `[data-theme="${theme}"] {`;
    const start = css.indexOf(selector);
    if (start < 0) throw new Error(`palette ${theme} not found in signal.css`);
    const end = css.indexOf("\n}", start);
    const body = css.slice(start + selector.length, end);
    const values = {};
    for (const match of body.matchAll(/^\s*--([a-z-]+):\s*([^;]+);/gm))
      values[match[1]] = match[2].trim();
    const scheme = /color-scheme:\s*(dark|light)/.exec(body)?.[1];
    if (!scheme) throw new Error(`palette ${theme}: no color-scheme`);
    blocks[theme] = { scheme, values };
  }
  const palettes = {};
  for (const theme of THEMES) {
    const merged = { ...blocks.obsidian.values, ...blocks[theme].values };
    const colors = {};
    for (const token of TOKENS) {
      const value = merged[token];
      if (!/^#(?:[0-9a-f]{3,4}|[0-9a-f]{6}|[0-9a-f]{8})$/i.test(value ?? ""))
        throw new Error(`palette ${theme}: --${token} is not a hex colour (${value})`);
      colors[token.replace(/-([a-z])/g, (_, c) => c.toUpperCase())] = toQtColor(value);
    }
    palettes[theme] = { scheme: blocks[theme].scheme, colors };
  }
  return palettes;
}

/** CSS #rrggbbaa → Qt #aarrggbb (Qt reads 8-digit hex alpha first). */
function toQtColor(value) {
  let hex = value.slice(1).toLowerCase();
  if (hex.length <= 4) hex = [...hex].map((c) => c + c).join("");
  return hex.length === 8 ? `#${hex.slice(6)}${hex.slice(0, 6)}` : `#${hex}`;
}

export async function exportFandoms() {
  const { fandoms } = await load("web/src/lib/fandoms.ts");
  // As on the website (src/data/editorial.ts): the curated portrait poster
  // first, then the catalogue artwork.
  const posters = JSON.parse(await readFile(path.join(root, "web/src/data/fandom-posters.json"), "utf8"));
  const curated = JSON.parse(await readFile(path.join(root, "web/src/data/curated-posters.json"), "utf8"));
  const byId = new Map(posters.map((poster) => [poster.fandomId, poster]));
  for (const poster of curated) byId.set(poster.fandomId, poster);
  // The same Wikipedia excerpts the website's fandom pages quote (CC BY-SA).
  const information = JSON.parse(await readFile(path.join(root, "web/src/data/fandom-information.json"), "utf8"));
  const wikipedia = /^https:\/\/(ru|en)\.wikipedia\.org\/wiki\/[^\s]+$/;
  return fandoms.map((fandom) => {
    const poster = byId.get(fandom.id);
    let art = null;
    if (poster?.src?.startsWith("/images/fandoms/")) {
      const file = poster.src.slice("/images/fandoms/".length);
      if (!/^[a-z]+-\d+(?:-poster(?:-480)?)?\.webp$/.test(file))
        throw new Error(`fandom ${fandom.id}: unexpected poster name ${file}`);
      if (!existsSync(path.join(root, "web/public/images/fandoms", file)))
        throw new Error(`fandom ${fandom.id}: poster ${file} is missing`);
      art = { file, width: poster.width, height: poster.height };
    }
    const info = information[fandom.id];
    const about = {};
    for (const locale of ["ru", "en"]) {
      const summary = info?.summary?.[locale]?.trim();
      const source = info?.sources?.[locale];
      if (summary && typeof source === "string" && wikipedia.test(source))
        about[locale] = { summary, source };
    }
    return {
      id: fandom.id,
      name: fandom.name,
      category: fandom.category,
      art,
      ...(Object.keys(about).length ? { about, checked: info.checked } : {}),
    };
  });
}

const json = (value) => JSON.stringify(value, null, 1) + "\n";

const appId = "watch.katsodi.Katsodi";
const xml = (text) => text.replaceAll("&", "&amp;").replaceAll("<", "&lt;").replaceAll(">", "&gt;");
const linuxFolder = "../../packaging/linux/";

/** The menu entry: what xdg menus, GNOME and KDE show, and the katsodi:// handler. */
export function desktopEntry({ ru, en, pl }) {
  return [
    "[Desktop Entry]",
    "Type=Application",
    "Name=Katsodi",
    `GenericName=${en.linuxDesktopGeneric}`,
    `GenericName[ru]=${ru.linuxDesktopGeneric}`,
    `GenericName[pl]=${pl.linuxDesktopGeneric}`,
    `Comment=${en.linuxDesktopComment}`,
    `Comment[ru]=${ru.linuxDesktopComment}`,
    `Comment[pl]=${pl.linuxDesktopComment}`,
    "Exec=katsodi %u",
    `Icon=${appId}`,
    "Terminal=false",
    "Categories=AudioVideo;Video;",
    "Keywords=watch;together;rooms;music;voice;",
    "Keywords[ru]=смотреть;вместе;комнаты;музыка;голос;",
    "Keywords[pl]=oglądać;razem;pokoje;muzyka;głos;",
    "MimeType=x-scheme-handler/katsodi;",
    "StartupNotify=true",
    `StartupWMClass=${appId}`,
    "SingleMainWindow=true",
    "",
  ].join("\n");
}

/** AppStream data for software centres and Flathub. */
export function metainfo({ ru, en, pl }) {
  return `<?xml version="1.0" encoding="UTF-8"?>
<!-- Generated by desktop/tools/export-resources.mjs from web/src/lib/i18n.ts. -->
<component type="desktop-application">
  <id>${appId}</id>
  <metadata_license>CC0-1.0</metadata_license>
  <project_license>AGPL-3.0-only</project_license>
  <name>Katsodi</name>
  <summary>${xml(en.linuxDesktopComment)}</summary>
  <summary xml:lang="ru">${xml(ru.linuxDesktopComment)}</summary>
  <summary xml:lang="pl">${xml(pl.linuxDesktopComment)}</summary>
  <description>
    <p>${xml(en.linuxDesktopComment)}.</p>
    <p xml:lang="ru">${xml(ru.linuxDesktopComment)}.</p>
    <p xml:lang="pl">${xml(pl.linuxDesktopComment)}.</p>
  </description>
  <developer id="watch.katsodi">
    <name>Katsodi</name>
  </developer>
  <launchable type="desktop-id">${appId}.desktop</launchable>
  <url type="homepage">https://katsodi.watch</url>
  <content_rating type="oars-1.1">
    <content_attribute id="social-chat">intense</content_attribute>
    <content_attribute id="social-audio">intense</content_attribute>
    <content_attribute id="social-info">mild</content_attribute>
  </content_rating>
  <provides>
    <binary>katsodi</binary>
  </provides>
  <supports>
    <control>pointing</control>
    <control>keyboard</control>
  </supports>
  <requires>
    <display_length compare="ge">768</display_length>
  </requires>
</component>
`;
}

export async function exportAll() {
  const strings = await exportStrings();
  return {
    "strings.json": json(strings),
    [`${linuxFolder}${appId}.desktop`]: desktopEntry(strings),
    [`${linuxFolder}${appId}.metainfo.xml`]: metainfo(strings),
    "palettes.json": json(await exportPalettes()),
    "fandoms.json": json(await exportFandoms()),
  };
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const files = await exportAll();
  if (process.argv.includes("--check")) {
    const stale = [];
    for (const [name, content] of Object.entries(files)) {
      const current = existsSync(path.join(out, name))
        ? (await readFile(path.join(out, name), "utf8")).replaceAll("\r\n", "\n")
        : null;
      if (current !== content) stale.push(name);
    }
    if (stale.length) {
      console.error(`Stale native resources: ${stale.join(", ")}. Run npm run native:export.`);
      process.exit(1);
    }
    console.log("Native resources are up to date.");
  } else {
    for (const [name, content] of Object.entries(files)) {
      await mkdir(path.dirname(path.join(out, name)), { recursive: true });
      await writeFile(path.join(out, name), content);
    }
    console.log(`Wrote ${Object.keys(files).map((name) => path.basename(name)).join(", ")}.`);
  }
}
