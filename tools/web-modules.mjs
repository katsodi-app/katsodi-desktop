// Paths of the Katsodi monorepo and the npm packages the tools borrow from the
// website. The website lives in web/ with its own node_modules; desktop/,
// android/ and ios/ have none, so tools that need esbuild, Playwright or the
// LiveKit server SDK load them from web/node_modules.
import { createRequire } from "node:module";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

/** The repository root: web/, desktop/, android/, ios/, docs/. */
export const repoRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
/** The website (Next.js): src/, public/, .env.local. */
export const webRoot = path.join(repoRoot, "web");
/** This client: resources/, qml/, tools/. */
export const desktopRoot = path.join(repoRoot, "desktop");

const require = createRequire(path.join(webRoot, "package.json"));

/** Imports an npm package installed for the website (run pnpm install in web/ first). */
export async function webImport(name) {
  try {
    return await import(pathToFileURL(require.resolve(name)).href);
  } catch (error) {
    throw new Error(`${name} is not installed in web/node_modules. Run pnpm install in web/ first. (${error.message})`);
  }
}
