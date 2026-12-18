// Files the application reads and writes, by absolute path.
export class Files {
    constructor() { this.files = new Map(); this.dirs = new Set(['/']); this.onwrite = null; this.keep = null; this.unkeep = null; }
    // Keep the files under a directory in the browser's storage, so they are
    // there next time (Argand Stage's library). They live in IndexedDB, which
    // holds a screen carrying a model of several megabytes; a library an
    // earlier page kept in localStorage is read and moved there. Storage that
    // is full or refused only loses the keeping, never the write.
    async persist(...directories) {
        const prefix = 'argand-file:';
        const dirs = directories.map(Files.norm);
        const under = path => dirs.some(dir => path.startsWith(dir + '/'));
        const db = await Files.database().catch(error => { console.warn('this browser keeps no IndexedDB', error); return null; });
        const known = path => {
            for (let at = path.lastIndexOf('/'); at > 0; at = path.lastIndexOf('/', at - 1)) this.dirs.add(path.slice(0, at));
        };
        try {
            const moved = [];
            for (let i = 0; i < localStorage.length; i++) {
                const key = localStorage.key(i);
                if (!key?.startsWith(prefix) || !under(key.slice(prefix.length))) continue;
                const path = key.slice(prefix.length);
                this.set(path, localStorage.getItem(key));
                known(path);
                moved.push([key, path]);
            }
            if (db) for (const [key, path] of moved)
                await Files.put(db, path, this.get(path)).then(() => localStorage.removeItem(key)).catch(() => {});
        } catch (error) { console.warn('the library could not be read from this browser', error); }
        if (db) {
            for (const [path, data] of await Files.all(db).catch(() => []))
                if (under(path)) { this.set(path, data); known(path); }
        }
        this.keep = (path, data) => {
            if (!under(path)) return;
            if (db) Files.put(db, path, data).catch(error => console.warn('the library could not be kept in this browser', error));
            else try { localStorage.setItem(prefix + path, new TextDecoder().decode(data)); }
            catch (error) { console.warn('the library could not be kept in this browser', error); }
        };
        // The kept copy of a file that is removed, or renamed to `to`, where its data is kept instead: both in one
        // step, so that a page closed in between never finds the file twice, or not at all.
        this.unkeep = (path, to = null, data = null) => {
            const moves = to !== null && under(to);
            if (!under(path)) { if (moves) this.keep(to, data); return; }
            if (db) Files.drop(db, path, moves ? to : null, data).catch(error => console.warn('the library could not be changed in this browser', error));
            else try {
                if (moves) localStorage.setItem(prefix + to, new TextDecoder().decode(data));
                localStorage.removeItem(prefix + path);
            } catch (error) { console.warn('the library could not be changed in this browser', error); }
        };
    }
    static database() {
        return new Promise((resolve, reject) => {
            const request = indexedDB.open('argand-files', 1);
            request.onupgradeneeded = () => request.result.createObjectStore('files');
            request.onsuccess = () => resolve(request.result);
            request.onerror = () => reject(request.error);
        });
    }
    static put(db, path, data) {
        return new Promise((resolve, reject) => {
            const write = db.transaction('files', 'readwrite');
            write.objectStore('files').put(data.slice(), path);
            write.oncomplete = () => resolve();
            write.onerror = () => reject(write.error);
        });
    }
    static drop(db, path, to, data) {
        return new Promise((resolve, reject) => {
            const change = db.transaction('files', 'readwrite'), store = change.objectStore('files');
            if (to !== null) store.put(data.slice(), to);
            store.delete(path);
            change.oncomplete = () => resolve();
            change.onerror = () => reject(change.error);
        });
    }
    static all(db) {
        return new Promise((resolve, reject) => {
            const store = db.transaction('files').objectStore('files');
            const keys = store.getAllKeys(), values = store.getAll();
            values.onsuccess = () => resolve(keys.result.map((key, i) => [key, values.result[i]]));
            values.onerror = () => reject(values.error);
        });
    }
    static norm(path) {
        const out = [];
        for (const part of path.split('/')) {
            if (!part || part === '.') continue;
            if (part === '..') out.pop(); else out.push(part);
        }
        return '/' + out.join('/');
    }
    set(path, data) { this.files.set(Files.norm(path), typeof data === 'string' ? new TextEncoder().encode(data) : data); }
    get(path) { return this.files.get(Files.norm(path)); }
    // A file renamed over whatever has the new name, as rename() does; false when there is no such file.
    move(from, to) {
        const path = Files.norm(from), target = Files.norm(to), data = this.files.get(path);
        if (!data) return false;
        if (path === target) return true;
        this.files.delete(path);
        this.files.set(target, data);
        this.unkeep?.(path, target, data);
        return true;
    }
    remove(path) {
        const at = Files.norm(path);
        if (!this.files.delete(at)) return false;
        this.unkeep?.(at);
        return true;
    }
    text(path) { const d = this.get(path); return d ? new TextDecoder().decode(d) : null; }
    list() { return [...this.files.keys()].sort(); }
}
