// Where the tests find the repository, the module, the native runners and
// the built pages; environment variables override the build-tree defaults.
import {dirname, join, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';

export function paths() {
    const repo = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..');
    return {
        repo,
        wasm: process.env.ARGAND_GALLERY_WASM ?? join(repo, 'build-gallery', 'wasm', 'argand.wasm'),
        runners: process.env.SCENE_JSON_DIR ?? join(repo, 'build-scene'),
        install: process.env.ARGAND_INSTALL ?? join(repo, 'install'),
        dist: process.env.ARGAND_GALLERY_DIST ?? join(repo, 'dist'),
        terminal: process.env.ARGAND_TERMINAL_GALLERY ?? join(repo, 'build-terminal', 'argand-gallery'),
    };
}
