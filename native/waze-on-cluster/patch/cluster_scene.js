// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';

/* A closed set of requests. Neither the socket, the saved preferences nor
 * the command line can supply a URL or an alternate display identifier. */
var values = { showSpeedLimit: 'yes', showCompass: 'yes', showETA: 'yes', maneuverLayout: 'topAligned' };
var keys = Object.keys(values);
var base = 'maps:/car/instrumentcluster/map';
var urls = [];
for (var index = 0; index < 16; ++index) {
    var query = keys.filter(function (_, i) { return index & (1 << i); })
        .map(function (k) { return k + '=' + values[k]; }).join('&');
    urls.push(base + (query ? '?' + query : ''));
}

/* This is a separate choice, never a reinterpretation of a saved map.
 * Keep the four requested hints identical in the two layouts. */
var full = 31;
urls[full] = urls[15].replace('/map?', '?');
function validMask(n) {
    return Number.isInteger(n) && ((n >= 0 && n <= 15) || n === full);
}

function fromOptions(options) {
    if (!options || Array.isArray(options) || typeof options !== 'object' ||
        Object.keys(options).some(function (k) {
            return (k !== 'fullCluster' && !Object.prototype.hasOwnProperty.call(values, k)) || options[k] !== true;
        })) throw new Error('invalid scene options');
    var mask = keys.reduce(function (m, k, i) {
        return m | (Object.prototype.hasOwnProperty.call(options, k) ? 1 << i : 0);
    }, 0);
    if (Object.prototype.hasOwnProperty.call(options, 'fullCluster')) {
        if (mask !== 15) throw new Error('full cluster needs all four requests');
        mask = full;
    }
    return { options: options, mask: mask, url: urls[mask] };
}

function maskOf(s) {
    return typeof s === 'string' && validMask(Number(s)) && String(Number(s)) === s ? Number(s) : -1;
}

/* Preserve the owner's existing panel, capture mode, size and safe area.
 * The scene button only applies an already saved selection. */
function withMask(args, mask) {
    if (!Array.isArray(args) || !args.length || !validMask(mask))
        throw new Error('invalid scene plan');
    var out = args.slice(), at = out.indexOf('--scene-mask');
    if (at >= 0) {
        if (at !== out.lastIndexOf('--scene-mask') || maskOf(out[at + 1]) < 0)
            throw new Error('invalid previous scene');
        out.splice(at, 2);
    }
    if (mask) out.push('--scene-mask', String(mask));
    return out;
}

function status(draft, st, busy) {
    if (draft.error) return draft;
    var hasPlan = validMask(st.sceneMask);
    var blocked = st.conflict || st.recovered || st.foreign || st.ours || st.backup ||
        !st.known || !st.complete || st.binary !== 'original' || (st.pending && st.pending !== 'apply');
    var safe = !busy && hasPlan && !blocked && (st.state === 'patched' || st.pending === 'apply');
    draft.transport = 'cluster-showui';
    draft.fullClusterAvailable = true;
    draft.plannedMask = hasPlan ? st.sceneMask : null;
    draft.plannedUrl = hasPlan ? urls[st.sceneMask] : null;
    draft.editable = !!safe;
    draft.canApply = !!safe && draft.mask !== st.sceneMask;
    draft.stage = busy ? 'busy' : blocked || !safe ? (st.state === 'original' ? 'map-off' : 'unavailable')
        : draft.canApply ? 'saved' : st.pending === 'apply' ? 'pending' : 'loaded';
    return draft;
}

/* Only the complete expression for the already addressed cluster request
 * qualifies. Keep the existing start of the URL and the original suffix
 * after its terminator. The initial display URL is intentionally unchanged. */
var prefix = 'mCinemoCarPlay->ShowUI(';
var stock = prefix + ' ::carplay::CarPlayConstantsRepository::alternateDisplayUrl().c_str(), ' +
    '::carplay::CarPlayConstantsRepository::alternateDisplayUuid().c_str())\0';
var forms = [stock];
for (var m = 1; m < urls.length; ++m) {
    if (!urls[m]) continue;
    var text = prefix + '\0' + urls[m] + '\0';
    if (text.length > stock.length) throw new Error('scene too long');
    forms[m] = text + stock.slice(text.length);
}
var limit = prefix.length + 1 + urls[15].length + 1;

function identify(buf, start, plain) {
    var actual = buf.toString('latin1', start, start + stock.length);
    if (actual === plain.toString('latin1') + stock.slice(plain.length)) return 0;
    return forms.indexOf(actual);
}

function parts(mask, firstSize) {
    if (!validMask(mask) || !mask) throw new Error('invalid scene');
    var size = prefix.length + 1 + urls[mask].length + 1;
    if (firstSize >= size || firstSize > 128 || size - firstSize > 128) throw new Error('scene record sizes');
    var b = Buffer.from(forms[mask].slice(0, size), 'latin1');
    return [b.slice(0, firstSize).toString('hex'), b.slice(firstSize).toString('hex')];
}

module.exports = { validMask: validMask, values: values, urls: urls, fromOptions: fromOptions, maskOf: maskOf, withMask: withMask, status: status,
    identify: identify, parts: parts, limit: limit, prefixSize: prefix.length + 1 };
