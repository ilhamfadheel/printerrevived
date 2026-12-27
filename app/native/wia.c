/*
 * printerrevived-wia - Windows scanner helper for the scanner app.
 *
 * Speaks the same command line and file format as `hpscan -S` on macOS, using Windows Image
 * Acquisition 2.0, so it works with every scanner that has a Windows (WIA) driver.
 *
 *   printerrevived-wia -L                                   list scanners: id<TAB>name
 *   printerrevived-wia -d ID -m Color|Gray|Lineart -r DPI -S FILE
 *   printerrevived-wia -B IN.bmp -r DPI -S FILE             convert a bitmap (used by the tests)
 *
 * Exit status: 0 done, 1 usage, 2 no WIA, 3 scanner not found, 4 busy, 5 no picture,
 * 6 cannot write, 7 stopped because FILE.stop appeared.
 */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <ole2.h>
#include <shlwapi.h>
#include <sti.h>
#include <wia.h>
#include <fcntl.h>
#include <io.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { OK = 0, USAGE = 1, NO_WIA = 2, NOT_FOUND = 3, BUSY = 4, NO_PICTURE = 5, NO_WRITE = 6, STOPPED = 7 };

static WCHAR stop_file[MAX_PATH * 2];

static BOOL stop_asked(void)
{
    return stop_file[0] && GetFileAttributesW(stop_file) != INVALID_FILE_ATTRIBUTES;
}

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }

/* Writes a complete bitmap as "SCAN1" rows, top row first. */
static int bmp_to_stream(const uint8_t *b, size_t len, int dpi, int want_gray, FILE *f)
{
    if (len < 54 || b[0] != 'B' || b[1] != 'M') return NO_PICTURE;
    uint32_t info = rd32(b + 14);
    if (info < 40 || info > len - 14) return NO_PICTURE;
    int32_t w = (int32_t)rd32(b + 18), h = (int32_t)rd32(b + 22);
    uint32_t bits = rd16(b + 28), packing = rd32(b + 30), used = rd32(b + 46);
    BOOL top_down = h < 0;
    if (top_down) h = -h;
    if (w <= 0 || h <= 0 || w > 30000 || h > 60000 || packing != BI_RGB) return NO_PICTURE;
    if (bits != 1 && bits != 8 && bits != 24 && bits != 32) return NO_PICTURE;

    size_t colors = bits <= 8 ? (used ? used : (size_t)1 << bits) : 0;
    const uint8_t *pal = b + 14 + info;
    if (colors > 256 || 14 + (size_t)info + colors * 4 > len) return NO_PICTURE;
    size_t stride = (((size_t)w * bits + 31) / 32) * 4, at = rd32(b + 10);
    /* Some drivers leave the pixel offset empty. */
    if (at < 14 + info) at = 14 + info + colors * 4;
    if (at > len) return NO_PICTURE;
    size_t rows = (len - at) / stride;
    if (rows > (size_t)h) rows = h;
    if (rows == 0) return NO_PICTURE;
    /* A bottom-up bitmap that was cut short is missing its top, not its end. */
    size_t missing = top_down ? 0 : (size_t)h - rows;

    int ch = want_gray || bits <= 8 ? 1 : 3;
    for (size_t i = 0; ch == 1 && !want_gray && i < colors; i++)
        if (pal[i * 4] != pal[i * 4 + 1] || pal[i * 4] != pal[i * 4 + 2]) ch = 3;

    char head[65];
    int n = snprintf(head, sizeof head, "SCAN1 %d %zu %d %d", (int)w, rows, ch, dpi);
    memset(head + n, ' ', 64 - n);
    head[63] = '\n';
    if (fwrite(head, 1, 64, f) != 64) return NO_WRITE;

    uint8_t *out = malloc((size_t)w * ch);
    if (!out) return NO_WRITE;
    int rc = OK;
    for (size_t y = 0; y < rows && rc == OK; y++) {
        size_t src = top_down ? y : (size_t)h - 1 - y - missing;
        const uint8_t *row = b + at + src * stride;
        for (int32_t x = 0; x < w; x++) {
            uint8_t bl, g, r;
            if (bits >= 24) {
                const uint8_t *p = row + (size_t)x * (bits / 8);
                bl = p[0]; g = p[1]; r = p[2];
            } else {
                size_t ix = bits == 8 ? row[x] : (row[x / 8] >> (7 - x % 8)) & 1;
                if (ix >= colors) ix = 0;
                bl = pal[ix * 4]; g = pal[ix * 4 + 1]; r = pal[ix * 4 + 2];
            }
            if (ch == 3) { out[x * 3] = r; out[x * 3 + 1] = g; out[x * 3 + 2] = bl; }
            else out[x] = (uint8_t)((r * 77 + g * 150 + bl * 29) >> 8);
        }
        if (fwrite(out, 1, (size_t)w * ch, f) != (size_t)w * ch) rc = NO_WRITE;
    }
    free(out);
    return rc;
}

/* ---- WIA ---------------------------------------------------------------------------- */

static int status_of(HRESULT hr)
{
    switch (hr) {
    case WIA_ERROR_BUSY: case WIA_ERROR_WARMING_UP: case WIA_ERROR_DEVICE_LOCKED: return BUSY;
    case WIA_ERROR_OFFLINE: case WIA_ERROR_DEVICE_COMMUNICATION: case WIA_S_NO_DEVICE_AVAILABLE: return NOT_FOUND;
    default: return NO_PICTURE;
    }
}

static HRESULT read_prop(IWiaPropertyStorage *s, PROPID id, PROPVARIANT *v)
{
    PROPSPEC spec = { .ulKind = PRSPEC_PROPID, .propid = id };
    PropVariantInit(v);
    return IWiaPropertyStorage_ReadMultiple(s, 1, &spec, v);
}

static LONG read_long(IWiaPropertyStorage *s, PROPID id, LONG other)
{
    PROPVARIANT v;
    LONG n = other;
    if (read_prop(s, id, &v) == S_OK && v.vt == VT_I4) n = v.lVal;
    PropVariantClear(&v);
    return n;
}

static HRESULT write_long(IWiaPropertyStorage *s, PROPID id, LONG n)
{
    PROPSPEC spec = { .ulKind = PRSPEC_PROPID, .propid = id };
    PROPVARIANT v;
    PropVariantInit(&v);
    v.vt = VT_I4;
    v.lVal = n;
    HRESULT hr = IWiaPropertyStorage_WriteMultiple(s, 1, &spec, &v, WIA_IPA_FIRST);
    if (FAILED(hr)) fprintf(stderr, "printerrevived-wia: property %lu = %ld refused (%08lx)\n", id, n, hr);
    return hr;
}

static HRESULT write_guid(IWiaPropertyStorage *s, PROPID id, const GUID *g)
{
    PROPSPEC spec = { .ulKind = PRSPEC_PROPID, .propid = id };
    PROPVARIANT v;
    PropVariantInit(&v);
    v.vt = VT_CLSID;
    v.puuid = (CLSID *)g;
    return IWiaPropertyStorage_WriteMultiple(s, 1, &spec, &v, WIA_IPA_FIRST);
}

/* Largest value a ranged property takes, or 0. */
static LONG range_max(IWiaPropertyStorage *s, PROPID id)
{
    PROPSPEC spec = { .ulKind = PRSPEC_PROPID, .propid = id };
    ULONG flags = 0;
    PROPVARIANT v;
    LONG max = 0;
    PropVariantInit(&v);
    if (IWiaPropertyStorage_GetPropertyAttributes(s, 1, &spec, &flags, &v) == S_OK
        && (flags & WIA_PROP_RANGE) && v.vt == (VT_VECTOR | VT_I4) && v.cal.cElems > WIA_RANGE_MAX)
        max = v.cal.pElems[WIA_RANGE_MAX];
    PropVariantClear(&v);
    return max;
}

static void print_utf8(const WCHAR *w)
{
    char buf[2048];
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, sizeof buf, NULL, NULL) > 0) fputs(buf, stdout);
}

static int list_scanners(IWiaDevMgr2 *mgr)
{
    IEnumWIA_DEV_INFO *all = NULL;
    HRESULT hr = IWiaDevMgr2_EnumDeviceInfo(mgr, WIA_DEVINFO_ENUM_LOCAL, &all);
    if (hr != S_OK || !all) return OK;      /* nothing attached is not an error */
    IWiaPropertyStorage *dev;
    ULONG got;
    while (IEnumWIA_DEV_INFO_Next(all, 1, &dev, &got) == S_OK && got == 1) {
        PROPVARIANT id, name;
        LONG type = read_long(dev, WIA_DIP_DEV_TYPE, 0);
        if (read_prop(dev, WIA_DIP_DEV_ID, &id) == S_OK && read_prop(dev, WIA_DIP_DEV_NAME, &name) == S_OK
            && GET_STIDEVICE_TYPE(type) == StiDeviceTypeScanner && id.vt == VT_BSTR && name.vt == VT_BSTR) {
            print_utf8(id.bstrVal);
            putchar('\t');
            print_utf8(name.bstrVal);
            putchar('\n');
        }
        PropVariantClear(&id);
        PropVariantClear(&name);
        IWiaPropertyStorage_Release(dev);
    }
    IEnumWIA_DEV_INFO_Release(all);
    return OK;
}

/* The driver writes the picture into `mem`; every progress call may cancel it. */
typedef struct { IWiaTransferCallback face; LONG refs; IStream *mem; HRESULT err; } Sink;

static HRESULT STDMETHODCALLTYPE sink_query(IWiaTransferCallback *me, REFIID iid, void **out)
{
    if (IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_IWiaTransferCallback)) {
        *out = me;
        IWiaTransferCallback_AddRef(me);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE sink_ref(IWiaTransferCallback *me) { return InterlockedIncrement(&((Sink *)me)->refs); }
static ULONG STDMETHODCALLTYPE sink_release(IWiaTransferCallback *me) { return InterlockedDecrement(&((Sink *)me)->refs); }
static HRESULT STDMETHODCALLTYPE sink_event(IWiaTransferCallback *me, LONG flags, WiaTransferParams *p)
{
    (void)flags;
    if (p && FAILED(p->hrErrorStatus)) ((Sink *)me)->err = p->hrErrorStatus;
    return stop_asked() ? S_FALSE : S_OK;       /* S_FALSE cancels the transfer */
}
static HRESULT STDMETHODCALLTYPE sink_stream(IWiaTransferCallback *me, LONG flags, BSTR item, BSTR full, IStream **out)
{
    (void)flags; (void)item; (void)full;
    Sink *s = (Sink *)me;
    *out = NULL;
    if (s->mem) return WIA_STATUS_SKIP_ITEM;    /* one page per scan */
    s->mem = SHCreateMemStream(NULL, 0);
    if (!s->mem) return E_OUTOFMEMORY;
    IStream_AddRef(s->mem);
    *out = s->mem;
    return S_OK;
}
static IWiaTransferCallbackVtbl sink_table = { sink_query, sink_ref, sink_release, sink_event, sink_stream };

/* The glass if there is one, otherwise the first thing that can scan. */
static IWiaItem2 *pick_source(IWiaItem2 *root)
{
    IEnumWiaItem2 *kids = NULL;
    IWiaItem2 *best = NULL, *it;
    ULONG got;
    if (IWiaItem2_EnumChildItems(root, NULL, &kids) != S_OK || !kids) return NULL;
    while (IEnumWiaItem2_Next(kids, 1, &it, &got) == S_OK && got == 1) {
        GUID kind = { 0 };
        LONG type = 0;
        IWiaItem2_GetItemCategory(it, &kind);
        IWiaItem2_GetItemType(it, &type);
        BOOL flat = IsEqualGUID(&kind, &WIA_CATEGORY_FLATBED);
        if ((type & WiaItemTypeTransfer) && (flat || !best)) {
            if (best) IWiaItem2_Release(best);
            best = it;
            if (flat) break;
        } else IWiaItem2_Release(it);
    }
    IEnumWiaItem2_Release(kids);
    return best;
}

static int scan(IWiaDevMgr2 *mgr, const WCHAR *id, const WCHAR *mode, int dpi, FILE *f)
{
    IWiaItem2 *root = NULL, *src = NULL;
    IWiaPropertyStorage *props = NULL;
    IWiaTransfer *move = NULL;
    Sink sink = { .face = { &sink_table }, .refs = 1 };
    int rc = NO_PICTURE;
    BSTR name = SysAllocString(id);
    HRESULT hr = IWiaDevMgr2_CreateDevice(mgr, 0, name, &root);
    SysFreeString(name);
    if (hr != S_OK || !root) {
        fprintf(stderr, "printerrevived-wia: cannot open the scanner (%08lx)\n", hr);
        return status_of(hr) == BUSY ? BUSY : NOT_FOUND;
    }
    src = pick_source(root);
    if (!src) goto done;
    if (IWiaItem2_QueryInterface(src, &IID_IWiaPropertyStorage, (void **)&props) != S_OK) goto done;

    BOOL color = !wcscmp(mode, L"Color"), lineart = !wcscmp(mode, L"Lineart");
    write_guid(props, WIA_IPA_FORMAT, &WiaImgFmt_BMP);
    write_long(props, WIA_IPA_TYMED, TYMED_FILE);
    if (FAILED(write_long(props, WIA_IPA_DATATYPE, color ? WIA_DATA_COLOR : lineart ? WIA_DATA_THRESHOLD : WIA_DATA_GRAYSCALE)))
        write_long(props, WIA_IPS_CUR_INTENT, color ? WIA_INTENT_IMAGE_TYPE_COLOR
                   : lineart ? WIA_INTENT_IMAGE_TYPE_TEXT : WIA_INTENT_IMAGE_TYPE_GRAYSCALE);
    write_long(props, WIA_IPS_XRES, dpi);
    write_long(props, WIA_IPS_YRES, dpi);
    write_long(props, WIA_IPS_XPOS, 0);
    write_long(props, WIA_IPS_YPOS, 0);
    LONG wide = range_max(props, WIA_IPS_XEXTENT), high = range_max(props, WIA_IPS_YEXTENT);
    if (wide > 0) write_long(props, WIA_IPS_XEXTENT, wide);
    if (high > 0) write_long(props, WIA_IPS_YEXTENT, high);
    /* The driver may have settled on a different resolution; the file must say the real one. */
    dpi = (int)read_long(props, WIA_IPS_XRES, dpi);

    if (IWiaItem2_QueryInterface(src, &IID_IWiaTransfer, (void **)&move) != S_OK) goto done;
    for (int waited = 0;; waited += 3) {
        sink.err = S_OK;
        hr = IWiaTransfer_Download(move, 0, &sink.face);
        HRESULT why = FAILED(hr) ? hr : sink.err;
        if (stop_asked()) { rc = STOPPED; goto done; }
        if (SUCCEEDED(why)) break;
        fprintf(stderr, "printerrevived-wia: transfer failed (%08lx)\n", why);
        rc = status_of(why);
        if (rc != BUSY || waited >= 45) goto done;
        if (sink.mem) { IStream_Release(sink.mem); sink.mem = NULL; }
        Sleep(3000);
    }
    rc = NO_PICTURE;
    STATSTG st;
    if (sink.mem && IStream_Stat(sink.mem, &st, STATFLAG_NONAME) == S_OK && st.cbSize.QuadPart > 0) {
        size_t len = (size_t)st.cbSize.QuadPart, at = 0;
        uint8_t *bytes = malloc(len);
        LARGE_INTEGER zero = { 0 };
        IStream_Seek(sink.mem, zero, STREAM_SEEK_SET, NULL);
        while (bytes && at < len) {
            ULONG got = 0, ask = len - at > 1 << 20 ? 1 << 20 : (ULONG)(len - at);
            /* shlwapi.h has an unrelated function called IStream_Read. */
            if (FAILED(sink.mem->lpVtbl->Read(sink.mem, bytes + at, ask, &got)) || got == 0) break;
            at += got;
        }
        if (bytes && at == len) rc = bmp_to_stream(bytes, len, dpi, !color, f);
        free(bytes);
    }
done:
    if (sink.mem) IStream_Release(sink.mem);
    if (move) IWiaTransfer_Release(move);
    if (props) IWiaPropertyStorage_Release(props);
    if (src) IWiaItem2_Release(src);
    IWiaItem2_Release(root);
    return rc;
}

static int convert(const WCHAR *path, int dpi, FILE *f)
{
    FILE *in = _wfopen(path, L"rb");
    if (!in) return NOT_FOUND;
    fseek(in, 0, SEEK_END);
    long len = ftell(in);
    rewind(in);
    uint8_t *bytes = len > 0 ? malloc(len) : NULL;
    int rc = bytes && fread(bytes, 1, len, in) == (size_t)len ? bmp_to_stream(bytes, len, dpi, 0, f) : NO_PICTURE;
    free(bytes);
    fclose(in);
    return rc;
}

int wmain(int argc, WCHAR **argv)
{
    const WCHAR *id = NULL, *mode = L"Color", *out = NULL, *bmp = NULL;
    int dpi = 300, list = 0;
    for (int i = 1; i < argc; i++) {
        const WCHAR *a = argv[i], *next = i + 1 < argc ? argv[i + 1] : NULL;
        if (!wcscmp(a, L"-L")) list = 1;
        else if (!next) return USAGE;
        else if (!wcscmp(a, L"-d")) id = argv[++i];
        else if (!wcscmp(a, L"-m")) mode = argv[++i];
        else if (!wcscmp(a, L"-r")) dpi = _wtoi(argv[++i]);
        else if (!wcscmp(a, L"-S")) out = argv[++i];
        else if (!wcscmp(a, L"-B")) bmp = argv[++i];
        else return USAGE;
    }
    if (!list && (!out || (!id && !bmp) || dpi < 1)) return USAGE;

    FILE *f = NULL;
    int rc = OK;
    if (!list) {
        _snwprintf(stop_file, MAX_PATH * 2 - 1, L"%ls.stop", out);
        f = _wfsopen(out, L"wb", _SH_DENYNO);   /* the app reads while this writes */
        if (!f) return NO_WRITE;
    }
    if (bmp) rc = convert(bmp, dpi, f);
    else {
        IWiaDevMgr2 *mgr = NULL;
        CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        HRESULT hr = CoCreateInstance(&CLSID_WiaDevMgr2, NULL, CLSCTX_LOCAL_SERVER, &IID_IWiaDevMgr2, (void **)&mgr);
        if (FAILED(hr)) {
            fprintf(stderr, "printerrevived-wia: Windows Image Acquisition is not available (%08lx)\n", hr);
            rc = NO_WIA;
        } else {
            rc = list ? list_scanners(mgr) : scan(mgr, id, mode, dpi, f);
            IWiaDevMgr2_Release(mgr);
        }
        CoUninitialize();
    }
    if (f && fclose(f) != 0 && rc == OK) rc = NO_WRITE;
    return rc;
}
