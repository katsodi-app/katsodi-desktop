// Exports the website's chat stickers (src/components/chat-sticker.tsx) as
// PNG files for the desktop app, so both show the same artwork:
//   node native-desktop/tools/export-stickers.mjs
// Writes native-desktop/resources/stickers/<id>.png at 192 x 192 (96 px at 2x).
import { build } from "esbuild";
import { mkdirSync, writeFileSync, rmSync, mkdtempSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import { pathToFileURL, fileURLToPath } from "node:url";
import { chromium } from "@playwright/test";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const out = path.join(root, "native-desktop/resources/stickers");
const work = mkdtempSync(path.join(tmpdir(), "katsodi-stickers-"));
try {
  // The component as it is on the website, rendered to static SVG markup.
  await build({
    stdin: {
      contents: `
        import { createElement } from "react";
        import { renderToStaticMarkup } from "react-dom/server";
        import { ChatSticker } from "./src/components/chat-sticker.tsx";
        import { stickerIds } from "./src/lib/chat-media.ts";
        export const svgs = Object.fromEntries(stickerIds.map((id) =>
          [id, renderToStaticMarkup(createElement(ChatSticker, { id, label: id }))]));`,
      resolveDir: root,
      loader: "tsx",
    },
    bundle: true,
    platform: "node",
    format: "esm",
    jsx: "automatic",
    // React stays an ordinary import, resolved from the project.
    external: ["react", "react-dom", "react/jsx-runtime"],
    outfile: path.join(root, "native-desktop/tools/.stickers-render.mjs"),
    alias: { "@": path.join(root, "src") },
    logLevel: "error",
  });
  const rendered = path.join(root, "native-desktop/tools/.stickers-render.mjs");
  const { svgs } = await import(pathToFileURL(rendered).href);
  rmSync(rendered);
  mkdirSync(out, { recursive: true });
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 192, height: 192 }, deviceScaleFactor: 1 });
  for (const [id, markup] of Object.entries(svgs)) {
    const svg = markup.replace("<svg ", '<svg width="192" height="192" ');
    await page.setContent(`<html><body style="margin:0;background:transparent">${svg}</body></html>`);
    writeFileSync(
      path.join(out, `${id}.png`),
      await page.screenshot({ omitBackground: true, clip: { x: 0, y: 0, width: 192, height: 192 } }),
    );
  }
  await browser.close();
  console.log(`Wrote ${Object.keys(svgs).length} stickers to ${path.relative(root, out)}`);
} finally {
  rmSync(work, { recursive: true, force: true });
}
