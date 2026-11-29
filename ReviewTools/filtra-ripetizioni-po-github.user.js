// ==UserScript==
// @name         GitHub — Filtra ripetizioni dai PO
// @namespace    daix-tools
// @version      1.2.1
// @description  Nasconde le righe AutoTL e le aggiunte di 5 o più parole presenti nei msgstr di almeno 3 file PO locali.
// @match        https://github.com/*/*/pull/*
// @run-at       document-idle
// @sandbox      DOM
// @grant        GM_addStyle
// @noframes
// ==/UserScript==

(() => {
    "use strict";

    const hostId = "daix-po-review";
    if (document.getElementById(hostId)) return;

    const minWords = 5;
    const minFiles = 3;
    const autoTl = /\b(?:signal_)?autotl\b/iu;
    const breaks = /\\r\\n|\\[rn]|\r\n|[\r\n]/u;
    const field = /^(msgctxt|msgid(?:_plural)?|msgstr(?:\[\d+\])?)\s+(.+)$/u;
    const escapes = { '"': '"', "\\": "\\", a: "\x07", b: "\b", f: "\f", n: "\n", r: "\r", t: "\t", v: "\v" };

    function keyFor(text) {
        const key = text.normalize("NFC").replace(/<\s*signal_autotl\s*>|\bsignal_autotl\b/giu, "")
            .split(breaks).map(part => part.replace(/\s+/gu, " ").trim()).join("\n").trim();
        const words = key.replace(/<[^<>\n]+>/gu, " ")
            .match(/[\p{L}\p{M}\p{N}]+(?:['’_\p{Pd}][\p{L}\p{M}\p{N}]+)*/gu) ?? [];
        return words.filter(word => /\p{L}/u.test(word)).length >= minWords ? key : "";
    }

    function unquote(text) {
        const match = /^"((?:\\.|[^"\\])*)"$/u.exec(text);
        return match ? match[1].replace(/\\(["\\abfnrtv])/gu, (_, code) => escapes[code]) : null;
    }

    function readPhrases(text) {
        const unique = new Set();
        let translations = [];
        let id = null;
        let current = null;

        function finish() {
            // An empty msgid identifies the catalog metadata.
            if (id?.join("")) {
                for (const parts of translations) {
                    const value = parts.join("");
                    for (const candidate of [value, ...value.split(breaks), ...parts]) {
                        const key = keyFor(candidate);
                        if (key) unique.add(key);
                    }
                }
            }
            translations = [];
            id = current = null;
        }

        for (const raw of text.split(/\r\n|[\r\n]/u)) {
            const line = raw.trim();
            if (!line || line.startsWith("#")) {
                finish();
                continue;
            }
            const declaration = field.exec(line);
            if (declaration) {
                const [, name, quoted] = declaration;
                if (name === "msgctxt" || name === "msgid") finish();
                const value = unquote(quoted);
                current = null;
                if (name === "msgid" && value !== null) {
                    id = current = [value];
                } else if (id && name.startsWith("msgstr") && value !== null) {
                    current = [value];
                    translations.push(current);
                }
            } else if (current) {
                const value = unquote(line);
                if (value !== null) current.push(value);
                else current = null;
            }
        }
        finish();
        return unique;
    }

    function readFile(start) {
        return new Promise((resolve, reject) => {
            const reader = new FileReader();
            reader.onload = () => resolve(reader.result);
            reader.onerror = () => reject(reader.error ?? new Error("Lettura fallita."));
            reader.onabort = () => reject(new DOMException("Lettura interrotta.", "AbortError"));
            start(reader);
        });
    }

    async function readCatalog(file) {
        // Pass a string through the userscript sandbox instead of a foreign ArrayBuffer.
        const initial = await readFile(reader => reader.readAsText(file, "utf-8"));
        const header = initial.slice(0, 4096);
        const charset = /"Content-Type:[^"\r\n]*charset\s*=\s*([-\w.]+)/iu.exec(header)?.[1];
        const encoding = !charset || /^(?:charset|utf-?8)$/iu.test(charset)
            ? "utf-8" : new TextDecoder(charset).encoding;
        const text = encoding === "utf-8" ? initial : await readFile(reader => reader.readAsText(file, encoding));
        if (!text.includes("\ufffd")) return text;

        // Validate ambiguous replacement characters using bytes allocated inside the sandbox.
        const dataUrl = await readFile(reader => reader.readAsDataURL(file));
        const binary = atob(dataUrl.slice(dataUrl.indexOf(",") + 1));
        const bytes = new Uint8Array(binary.length);
        for (let index = 0; index < binary.length; index++) bytes[index] = binary.charCodeAt(index);
        return new TextDecoder(encoding, { fatal: true }).decode(bytes);
    }

    function isCatalog(name) {
        return /\.po$/iu.test(name);
    }

    async function readDirectory(handle, path = handle.name, files = []) {
        for await (const child of handle.values()) {
            const childPath = path + "/" + child.name;
            if (child.kind === "directory") await readDirectory(child, childPath, files);
            else if (isCatalog(child.name)) {
                files.push({ key: childPath, name: child.name, open: () => child.getFile() });
            }
        }
        return files;
    }

    async function readDroppedEntry(entry, files) {
        if (entry.isDirectory) {
            const reader = entry.createReader();
            while (true) {
                const batch = await new Promise((resolve, reject) => reader.readEntries(resolve, reject));
                if (!batch.length) break;
                for (const child of batch) await readDroppedEntry(child, files);
            }
        } else if (entry.isFile && isCatalog(entry.name)) {
            files.push({
                key: entry.fullPath,
                name: entry.name,
                open: () => new Promise((resolve, reject) => entry.file(resolve, reject)),
            });
        }
    }

    function fileSelection(file) {
        return { key: file, name: file.name, open: () => file };
    }

    function selectedFiles(files) {
        return Array.from(files, fileSelection);
    }

    const cellSelector = 'td[data-diff-cell="text"], td.blob-code';
    const rowMark = "data-daix-po-hidden-row";
    const sideMark = "data-daix-po-hidden-side";
    const hidden = new Map();

    function diffChange(cell) {
        if (cell.classList.contains("blob-code-addition")) return "+";
        if (cell.classList.contains("blob-code-deletion")) return "-";
        return cell.getAttribute("data-code-marker") ??
            cell.querySelector("[data-diff-text-marker]")?.textContent.trim() ?? "";
    }

    function isNewSide(cell) {
        const side = cell.getAttribute("data-diff-side");
        // Legacy split tables alternate a line-number cell and a code cell for each side.
        return side !== null ? side !== "left" : !cell.nextElementSibling?.nextElementSibling?.matches(cellSelector);
    }

    function addedTranslation(cell, text, previousTranslations) {
        const change = diffChange(cell);
        if (change === "-" || (change !== "+" && !isNewSide(cell))) return "";

        const table = cell.closest("table");
        const file = cell.closest("[data-path]")?.getAttribute("data-path") ||
            table?.getAttribute("aria-label") || cell.closest(".file")?.querySelector("[data-path]")?.getAttribute("data-path") || "";
        if (!/\.po$/iu.test(file.trim())) return change === "+" ? text : "";

        const line = text.trim();
        const entry = field.exec(line);
        const number = Number(cell.getAttribute("data-line-number") ?? cell.previousElementSibling?.getAttribute("data-line-number"));
        const previous = previousTranslations.get(table);
        // A context line can establish the msgstr, but only within contiguous new-file lines.
        const inTranslation = entry ? entry[1].startsWith("msgstr")
            : line.startsWith('"') && previous?.inTranslation && number === previous.number + 1;
        if (Number.isInteger(number) && number > 0) {
            previousTranslations.set(table, { number, inTranslation });
        } else {
            previousTranslations.delete(table);
        }
        return change === "+" && inTranslation ? unquote(entry?.[2] ?? line) ?? "" : "";
    }

    function filterDiff(active, phrases) {
        const next = new Map();
        let count = 0;
        if (active) {
            const rows = new Map();
            const previousTranslations = new Map();
            for (const cell of document.querySelectorAll(cellSelector)) {
                const row = cell.closest("tr");
                if (!row || cell.classList.contains("blob-code-empty")) continue;
                const code = cell.querySelector("[data-diff-text-inner], .blob-code-inner") ?? cell;
                const text = code.textContent;
                if (!text.trim() && !/^\d+$/u.test(cell.getAttribute("data-line-number") ?? "")) continue;
                const added = phrases.size > 0 ? addedTranslation(cell, text, previousTranslations) : "";
                const matches = autoTl.test(text) || (added !== "" && phrases.has(keyFor(added)));
                if (!rows.has(row)) rows.set(row, []);
                rows.get(row).push({ code, matches });
            }
            for (const [row, sides] of rows) {
                const repeated = sides.filter(side => side.matches);
                if (!repeated.length) continue;
                count += repeated.length;
                if (repeated.length === sides.length &&
                    !row.querySelector('textarea, [contenteditable="true"], .inline-comments, [data-testid*="comment-thread"]')) {
                    next.set(row, rowMark);
                } else {
                    for (const { code } of repeated) next.set(code, sideMark);
                }
            }
        }
        for (const [node, mark] of hidden) {
            if (next.get(node) !== mark) node.removeAttribute(mark);
        }
        hidden.clear();
        for (const [node, mark] of next) {
            if (!node.hasAttribute(mark)) node.setAttribute(mark, "");
            hidden.set(node, mark);
        }
        return count;
    }

    const globalCss = `[${rowMark}] { display: none !important; }
        [${sideMark}] { visibility: hidden !important; }`;
    GM_addStyle(globalCss);

    function element(tag, parent, text) {
        const node = document.createElement(tag);
        if (text) node.textContent = text;
        parent.append(node);
        return node;
    }

    const host = document.createElement("div");
    host.id = hostId;
    const shadow = host.attachShadow({ mode: "closed" });
    element("style", shadow, `
        :host { position: fixed; z-index: 10000; inset: auto 16px 16px auto; max-width: calc(100vw - 32px); }
        :host([hidden]) { display: none; }
        section { font: 13px/1.45 system-ui, sans-serif; color: var(--fgColor-default, #1f2328);
            background: var(--bgColor-default, white); border: 1px solid var(--borderColor-default, #d0d7de);
            border-radius: 8px; padding: 10px; box-shadow: 0 2px 12px #0002; }
        div { display: flex; flex-wrap: wrap; gap: 6px; }
        button { font: inherit; color: inherit; padding: 5px 9px; border-radius: 6px;
            border: 1px solid var(--borderColor-default, #d0d7de); background: var(--bgColor-muted, #f6f8fa);
            cursor: pointer; }
        button:disabled { opacity: .55; cursor: default; }
        p { margin: 6px 0 0; overflow-wrap: anywhere; }
        .drop-zone { border: 1px dashed var(--borderColor-default, #d0d7de); border-radius: 6px; padding: 6px 8px; }
        section[data-dragging] .drop-zone { border-color: var(--fgColor-accent, #0969da); }
    `);
    const panel = element("section", shadow);
    panel.setAttribute("aria-label", "Filtro ripetizioni PO");
    const controls = element("div", panel);
    const hasDirectoryPicker = typeof window.showDirectoryPicker === "function";
    const choose = element("button", controls, hasDirectoryPicker ? "Apri cartella .po" : "Scegli file .po");
    const toggle = element("button", controls);
    element("p", panel, "Trascina qui la cartella .po").className = "drop-zone";
    const status = element("p", panel);
    status.setAttribute("role", "status");
    const warning = element("p", panel);
    warning.setAttribute("role", "status");
    const input = element("input", panel);
    input.type = "file";
    input.accept = ".po";
    input.multiple = input.hidden = true;

    let phrases = new Set();
    let fileCount = 0;
    let enabled = true;
    let notice = "";
    let unreadable = [];
    let timer;
    let loading = false;

    function update() {
        clearTimeout(timer);
        timer = undefined;
        const onPr = /^\/[^/]+\/[^/]+\/pull\/\d+(?:\/|$)/u.test(location.pathname);
        host.hidden = !onPr;
        if (onPr && !host.isConnected) document.body.append(host);
        const count = filterDiff(onPr && enabled, phrases);
        toggle.textContent = enabled ? "Mostra righe filtrate" : "Nascondi righe filtrate";
        const summary = enabled ? `${count} righe nascoste` : "Righe filtrate visibili";
        const source = fileCount ? `${fileCount} file .po` : "AutoTL";
        status.textContent = notice || `${source} · ${summary}`;
        warning.hidden = loading || !unreadable.length;
        warning.textContent = unreadable.length
            ? `File illeggibili ${unreadable.length} · ${unreadable[0]}` : "";
        warning.title = unreadable.join("\n");
    }

    function schedule() {
        if (timer === undefined) timer = setTimeout(update, 80);
    }

    async function loadCatalogs(selectFiles) {
        if (loading) return;
        loading = true;
        choose.disabled = true;
        notice = "Ricerca dei file .po…";
        status.textContent = notice;

        try {
            const selected = await selectFiles();
            const files = [...new Map(selected.filter(({ name }) => isCatalog(name))
                .map(catalog => [catalog.key, catalog])).values()];
            if (files.length < minFiles) {
                phrases = new Set();
                fileCount = files.length;
                unreadable = [];
                notice = `Trovati ${fileCount} file .po. Ne servono almeno ${minFiles}.`;
                return;
            }

            const counts = new Map();
            const failures = [];
            for (const [index, catalog] of files.entries()) {
                notice = `Lettura file .po ${index + 1}/${files.length}`;
                if (index % 10 === 0) status.textContent = notice;
                try {
                    const file = await catalog.open();
                    const text = await readCatalog(file);
                    for (const key of readPhrases(text)) {
                        counts.set(key, (counts.get(key) ?? 0) + 1);
                    }
                } catch (error) {
                    failures.push(`${catalog.name} · ${error?.message || error?.name || "Errore di lettura"}`);
                }
            }
            phrases = new Set([...counts].filter(([, count]) => count >= minFiles).map(([key]) => key));
            fileCount = files.length - failures.length;
            unreadable = failures;
            enabled = true;
            notice = fileCount < minFiles ? `${fileCount} file .po leggibili. Ne servono almeno ${minFiles}.` : "";
        } catch (error) {
            if (error?.name === "AbortError") notice = "";
            else notice = "Impossibile aprire la cartella. Puoi trascinarla nel riquadro.";
        } finally {
            loading = false;
            choose.disabled = false;
            update();
        }
    }

    choose.addEventListener("click", () => {
        if (!hasDirectoryPicker) {
            input.click();
            return;
        }
        loadCatalogs(async () => readDirectory(await window.showDirectoryPicker({ mode: "read" })));
    });
    toggle.addEventListener("click", () => {
        enabled = !enabled;
        update();
    });
    input.addEventListener("change", () => {
        const files = selectedFiles(input.files);
        input.value = "";
        if (files.length) loadCatalogs(() => files);
    });
    panel.addEventListener("dragover", event => {
        if (!Array.from(event.dataTransfer?.types ?? []).includes("Files")) return;
        event.preventDefault();
        event.stopPropagation();
        event.dataTransfer.dropEffect = "copy";
        panel.setAttribute("data-dragging", "");
    });
    panel.addEventListener("dragleave", event => {
        if (!panel.contains(event.relatedTarget)) panel.removeAttribute("data-dragging");
    });
    panel.addEventListener("drop", event => {
        const data = event.dataTransfer;
        if (!Array.from(data?.types ?? []).includes("Files")) return;
        event.preventDefault();
        event.stopPropagation();
        panel.removeAttribute("data-dragging");

        // Capture the handles while the browser still exposes the drop data.
        const entries = [];
        const files = [];
        for (const item of data.items ?? []) {
            if (item.kind !== "file") continue;
            const entry = item.webkitGetAsEntry?.();
            if (entry) entries.push(entry);
            else {
                const file = item.getAsFile();
                if (file) files.push(fileSelection(file));
            }
        }
        if (!entries.length && !files.length) files.push(...selectedFiles(data.files));
        loadCatalogs(async () => {
            for (const entry of entries) await readDroppedEntry(entry, files);
            return files;
        });
    });

    new MutationObserver(schedule).observe(document.documentElement, {
        childList: true, subtree: true, characterData: true,
    });
    document.addEventListener("turbo:load", schedule);
    window.addEventListener("popstate", schedule);
    update();
})();
