// US-155: latest firmware release asked by the browser, never by the board. Shared by the
// dashboard (index.html) and the Firmware OTA page (update.html), inlined in both by the
// build scripts. Nothing goes to the network until latest() is called.
(function () {
    'use strict';

    const HOUR_MS = 3600 * 1000;
    const OK_TTL_MS = 6 * HOUR_MS;   // GitHub allows 60 requests per hour per address, shared by the network
    const ERROR_TTL_MS = HOUR_MS;
    const TIMEOUT_MS = 10000;
    const REPO_RE = /^[A-Za-z0-9_.-]+\/[A-Za-z0-9_.-]+$/;
    const GITHUB = 'https://github.com/';
    const KEY_PREFIX = 'esp32nut.release.';
    const MAX_PART = 0xFFFFFF;
    const DEFAULT_ENV = 'esp32-s3-standard';
    const inflight = {};

    // Same grammar as FirmwareVersion.h: "vX.Y.Z" or "vX.Y.Z-rcN". null when not a release version
    function parse(v) {
        const m = /^v(\d+)\.(\d+)\.(\d+)(-rc\d+)?$/.exec(typeof v === 'string' ? v : '');
        if (!m) return null;
        const parts = [Number(m[1]), Number(m[2]), Number(m[3])];
        if (parts.some((p) => p > MAX_PART)) return null;
        return { major: parts[0], minor: parts[1], patch: parts[2], prerelease: !!m[4] };
    }

    // <0, 0, >0 on two parse() results; a pre-release sorts before the release with the same numbers
    function compare(a, b) {
        if (a.major !== b.major) return a.major < b.major ? -1 : 1;
        if (a.minor !== b.minor) return a.minor < b.minor ? -1 : 1;
        if (a.patch !== b.patch) return a.patch < b.patch ? -1 : 1;
        if (a.prerelease !== b.prerelease) return a.prerelease ? -1 : 1;
        return 0;
    }

    // A build without a release version ("dev") is never offered an update
    function isNewer(current, latestTag) {
        const c = parse(current);
        const l = parse(latestTag);
        return !!(c && l && compare(l, c) > 0);
    }

    function validRepo(repo) {
        return typeof repo === 'string' && REPO_RE.test(repo);
    }

    function readCache(repo) {
        try {
            const raw = window.localStorage.getItem(KEY_PREFIX + repo);
            if (!raw) return null;
            const entry = JSON.parse(raw);
            if (!entry || typeof entry !== 'object' || typeof entry.ok !== 'boolean' ||
                typeof entry.checked_at !== 'number' || typeof entry.expires_at !== 'number') {
                return null;
            }
            return entry;
        } catch (e) {
            return null;
        }
    }

    function writeCache(repo, entry) {
        try {
            window.localStorage.setItem(KEY_PREFIX + repo, JSON.stringify(entry));
        } catch (e) {
            // No storage (private mode, quota): the next load asks again
        }
    }

    function fresh(entry, now) {
        // A clock moved back past checked_at makes the entry stale, not valid for longer
        return !!entry && entry.checked_at <= now && now < entry.expires_at;
    }

    function failure(kind, now, extra) {
        return Object.assign({ ok: false, kind: kind, checked_at: now, expires_at: now + ERROR_TTL_MS }, extra);
    }

    function normalize(json, now) {
        if (!json || typeof json !== 'object' || typeof json.tag_name !== 'string' || !json.tag_name || json.draft) {
            return failure('invalid', now);
        }
        const assets = (Array.isArray(json.assets) ? json.assets : [])
            .filter((a) => a && typeof a.name === 'string' && typeof a.browser_download_url === 'string' &&
                a.browser_download_url.indexOf(GITHUB) === 0)
            .map((a) => ({ name: a.name, url: a.browser_download_url, size: typeof a.size === 'number' ? a.size : 0 }));
        return {
            ok: true,
            tag: json.tag_name,
            published_at: typeof json.published_at === 'string' ? json.published_at : '',
            html_url: typeof json.html_url === 'string' && json.html_url.indexOf(GITHUB) === 0 ? json.html_url : '',
            assets: assets,
            checked_at: now,
            expires_at: now + OK_TTL_MS,
        };
    }

    async function request(repo) {
        const controller = typeof AbortController === 'function' ? new AbortController() : null;
        const timer = controller ? setTimeout(() => controller.abort(), TIMEOUT_MS) : null;
        let res;
        try {
            res = await fetch('https://api.github.com/repos/' + repo + '/releases/latest', {
                headers: { Accept: 'application/vnd.github+json' },
                cache: 'no-store',
                credentials: 'omit',
                signal: controller ? controller.signal : undefined,
            });
        } catch (e) {
            if (timer) clearTimeout(timer);
            return failure('network', Date.now());
        }
        const now = Date.now();
        try {
            if (res.status === 403 || res.status === 429) {
                const reset = Number(res.headers.get('X-RateLimit-Reset'));
                const retryAt = Number.isFinite(reset) && reset * 1000 > now ? reset * 1000 : now + ERROR_TTL_MS;
                return failure('rate_limit', now, { status: res.status, retry_at: retryAt, expires_at: retryAt });
            }
            if (res.status === 404) return failure('not_found', now, { status: 404 });
            if (!res.ok) return failure('http', now, { status: res.status });
            let json;
            try {
                json = await res.json();
            } catch (e) {
                return failure('invalid', Date.now());
            }
            return normalize(json, Date.now());
        } finally {
            if (timer) clearTimeout(timer);
        }
    }

    // Latest release of repo: from the cache while it is valid, otherwise from GitHub.
    // force (Check now) always asks GitHub. Every outcome, failures included, is cached
    function latest(repo, options) {
        const force = !!(options && options.force);
        if (!validRepo(repo)) return Promise.resolve(failure('invalid', Date.now()));
        if (!force) {
            const entry = readCache(repo);
            if (fresh(entry, Date.now())) return Promise.resolve(entry);
            if (inflight[repo]) return inflight[repo];
        }
        const p = request(repo).then((result) => {
            writeCache(repo, result);
            return result;
        });
        const tracked = p.finally(() => {
            if (inflight[repo] === tracked) delete inflight[repo];
        });
        inflight[repo] = tracked;
        return tracked;
    }

    // The cached outcome even when expired, or null. No network
    function cached(repo) {
        return validRepo(repo) ? readCache(repo) : null;
    }

    // The release file named by template ("{tag}" = tag of the release), or null
    function assetFor(release, template) {
        if (!release || !release.ok || typeof template !== 'string' || !template) return null;
        const name = template.split('{tag}').join(release.tag);
        const assets = Array.isArray(release.assets) ? release.assets : [];
        return assets.find((a) => a && a.name === name) || null;
    }

    // firmware.bin of this board in the versioned folder of the web installer site (GitHub
    // Pages), the same file as the release file. null for a pre-release, which is not published there
    function pagesUrl(repo, tag, template) {
        const v = parse(tag);
        // The environment is the part of the file name between the tag and "-ota.bin"; the ESP32-S3 name has none
        const m = /^esp32-nut-\{tag\}(?:-([A-Za-z0-9-]+))?-ota\.bin$/.exec(typeof template === 'string' ? template : '');
        if (!validRepo(repo) || !v || v.prerelease || !m) return null;
        const parts = repo.split('/');
        return 'https://' + parts[0].toLowerCase() + '.github.io/' + parts[1] + '/' + tag + '/' + (m[1] || DEFAULT_ENV) + '/firmware.bin';
    }

    const pad2 = (n) => String(n).padStart(2, '0');

    // Local time of this browser: "HH:MM"
    function hhmm(ms) {
        const d = new Date(ms);
        return pad2(d.getHours()) + ':' + pad2(d.getMinutes());
    }

    // Local date and time of this browser: "YYYY-MM-DD HH:MM". A fixed value, so a page left
    // open never shows an age that is out of date
    function dateTime(ms) {
        const d = new Date(ms);
        return d.getFullYear() + '-' + pad2(d.getMonth() + 1) + '-' + pad2(d.getDate()) + ' ' + hhmm(ms);
    }

    // Message shown on the page for a failed check, "" for a successful one
    function errorText(result) {
        if (!result || result.ok) return '';
        switch (result.kind) {
        case 'network':
            return 'Could not reach GitHub from this browser. Check the internet connection and try again.';
        case 'rate_limit':
            return 'GitHub rate limit reached for this network. Try again after ' + hhmm(result.retry_at) + '.';
        case 'not_found':
            return 'No release found.';
        case 'http':
            return 'GitHub answered HTTP ' + result.status + '.';
        default:
            return 'Invalid release data from GitHub.';
        }
    }

    window.ReleaseCheck = { parse, compare, isNewer, latest, cached, assetFor, pagesUrl, errorText, dateTime };
})();
