/*
 * printerrevived-print - prints pictures on Windows for PrinterRevived's agent tools.
 *
 *   printerrevived-print -L                                   printers: name TAB 1 if default TAB state
 *   printerrevived-print -J                                   waiting jobs, one per line
 *   printerrevived-print -c NAME-12                           cancels a job
 *   printerrevived-print -d NAME [-n copies] [-g] FILE        prints; writes NAME-<job number>
 *
 * FILE is anything the Windows Imaging Component reads (JPEG, PNG, TIFF with several pages, BMP,
 * GIF). Each page is fitted to the paper and never enlarged beyond its real size. -o OUT sends the
 * result to a file instead, which is how CI tests it with "Microsoft Print to PDF".
 */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <winspool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static int fail(const char *what)
{
    fprintf(stderr, "%s\n", what);
    return 1;
}

static void say(const WCHAR *s)
{
    static char out[8192];
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, out, sizeof out, NULL, NULL);
    if (n > 0) fputs(out, stdout);
}

static void *printer_list(DWORD *count)
{
    DWORD need = 0;
    DWORD flags = PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS;
    *count = 0;
    EnumPrintersW(flags, NULL, 2, NULL, 0, &need, count);
    void *buf = need ? malloc(need) : NULL;
    if (buf && !EnumPrintersW(flags, NULL, 2, buf, need, &need, count)) *count = 0;
    return buf;
}

static int list_printers(void)
{
    WCHAR preset[1024] = L"";
    DWORD size = 1024, n;
    GetDefaultPrinterW(preset, &size);
    PRINTER_INFO_2W *p = printer_list(&n);
    for (DWORD i = 0; i < n; i++) {
        DWORD st = p[i].Status;
        say(p[i].pPrinterName);
        printf("\t%d\t%s, %lu waiting\n", wcscmp(preset, p[i].pPrinterName) == 0,
               (p[i].Attributes & PRINTER_ATTRIBUTE_WORK_OFFLINE) || (st & PRINTER_STATUS_OFFLINE) ? "offline"
               : st & (PRINTER_STATUS_PAPER_OUT | PRINTER_STATUS_PAPER_JAM | PRINTER_STATUS_ERROR) ? "needs attention"
               : st & PRINTER_STATUS_PAUSED ? "paused" : "ready", p[i].cJobs);
    }
    free(p);
    return 0;
}

static int list_jobs(void)
{
    DWORD n;
    PRINTER_INFO_2W *p = printer_list(&n);
    for (DWORD i = 0; i < n; i++) {
        HANDLE h;
        DWORD need = 0, jobs = 0;
        if (!OpenPrinterW(p[i].pPrinterName, &h, NULL)) continue;
        EnumJobsW(h, 0, 200, 1, NULL, 0, &need, &jobs);
        JOB_INFO_1W *j = need ? malloc(need) : NULL;
        if (j && EnumJobsW(h, 0, 200, 1, (BYTE *)j, need, &need, &jobs)) {
            for (DWORD k = 0; k < jobs; k++) {
                say(p[i].pPrinterName);
                printf("-%lu ", j[k].JobId);
                say(j[k].pDocument ? j[k].pDocument : L"");
                printf("\n");
            }
        }
        free(j);
        ClosePrinter(h);
    }
    free(p);
    return 0;
}

static int cancel_job(WCHAR *job)
{
    WCHAR *dash = wcsrchr(job, L'-'), *end = NULL;
    if (!dash || dash == job) return fail("That is not a job number.");
    DWORD id = wcstoul(dash + 1, &end, 10);
    if (id == 0 || !end || *end) return fail("That is not a job number.");
    *dash = 0;
    HANDLE h;
    if (!OpenPrinterW(job, &h, NULL)) return fail("There is no such printer.");
    BOOL done = SetJobW(h, id, 0, NULL, JOB_CONTROL_DELETE);
    ClosePrinter(h);
    return done ? 0 : fail("The job could not be cancelled. It may have finished already.");
}

/* One page of the file as 24-bit rows, bottom padding included, or NULL. */
static uint8_t *load_page(IWICImagingFactory *wic, IWICBitmapDecoder *dec, UINT ix, UINT *w, UINT *h, double *dx, double *dy)
{
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *conv = NULL;
    uint8_t *px = NULL;
    if (FAILED(IWICBitmapDecoder_GetFrame(dec, ix, &frame))) return NULL;
    if (FAILED(IWICBitmapFrameDecode_GetSize(frame, w, h)) || *w == 0 || *h == 0 || *w > 30000 || *h > 60000) goto done;
    if (FAILED(IWICBitmapFrameDecode_GetResolution(frame, dx, dy)) || *dx < 10 || *dy < 10) *dx = *dy = 96;
    if (FAILED(IWICImagingFactory_CreateFormatConverter(wic, &conv))) goto done;
    if (FAILED(IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)frame, &GUID_WICPixelFormat24bppBGR,
                                              WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom))) goto done;
    uint64_t stride = ((uint64_t)*w * 3 + 3) & ~3ull, size = stride * *h;
    if (size > 0x7fffffff) goto done;
    px = malloc((size_t)size);
    if (px && FAILED(IWICFormatConverter_CopyPixels(conv, NULL, (UINT)stride, (UINT)size, px))) {
        free(px);
        px = NULL;
    }
done:
    if (conv) IWICFormatConverter_Release(conv);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    return px;
}

static BOOL draw_page(HDC dc, const uint8_t *px, UINT w, UINT h, double dx, double dy)
{
    int pw = GetDeviceCaps(dc, HORZRES), ph = GetDeviceCaps(dc, VERTRES);
    double sx = GetDeviceCaps(dc, LOGPIXELSX) / dx, sy = GetDeviceCaps(dc, LOGPIXELSY) / dy;
    double k = 1.0;
    if (w * sx * k > pw) k = pw / (w * sx);
    if (h * sy * k > ph) k = ph / (h * sy);
    int tw = (int)(w * sx * k), th = (int)(h * sy * k);
    BITMAPINFO bi = { .bmiHeader = { .biSize = sizeof(BITMAPINFOHEADER), .biWidth = (LONG)w, .biHeight = -(LONG)h,
                                     .biPlanes = 1, .biBitCount = 24, .biCompression = BI_RGB } };
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    return StretchDIBits(dc, (pw - tw) / 2, 0, tw, th, 0, 0, (int)w, (int)h, px, &bi, DIB_RGB_COLORS, SRCCOPY) != 0;
}

static int print_file(WCHAR *printer, const WCHAR *file, int copies, BOOL gray, const WCHAR *out)
{
    IWICImagingFactory *wic = NULL;
    IWICBitmapDecoder *dec = NULL;
    UINT pages = 0;
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return fail("Windows could not start its picture reader.");
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&wic)))
        return fail("Windows could not start its picture reader.");
    if (FAILED(IWICImagingFactory_CreateDecoderFromFilename(wic, file, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))
        || FAILED(IWICBitmapDecoder_GetFrameCount(dec, &pages)) || pages == 0)
        return fail("The picture could not be read.");

    HANDLE h;
    if (!OpenPrinterW(printer, &h, NULL)) return fail("There is no such printer.");
    LONG size = DocumentPropertiesW(NULL, h, printer, NULL, NULL, 0);
    DEVMODEW *mode = size > 0 ? calloc(1, (size_t)size) : NULL;
    if (mode && DocumentPropertiesW(NULL, h, printer, mode, NULL, DM_OUT_BUFFER) == IDOK) {
        if (gray) { mode->dmFields |= DM_COLOR; mode->dmColor = DMCOLOR_MONOCHROME; }
        DocumentPropertiesW(NULL, h, printer, mode, mode, DM_IN_BUFFER | DM_OUT_BUFFER);
    }
    ClosePrinter(h);
    HDC dc = CreateDCW(L"WINSPOOL", printer, NULL, mode);
    if (!dc) return fail("The printer could not be opened.");

    const WCHAR *name = wcsrchr(file, L'\\');
    DOCINFOW doc = { .cbSize = sizeof doc, .lpszDocName = name ? name + 1 : file, .lpszOutput = out };
    int job = StartDocW(dc, &doc);
    if (job <= 0) return fail("The printer did not accept the job.");
    /* Copies are sent as pages, because many small printers ignore the setting. */
    for (int c = 0; c < copies; c++) {
        for (UINT i = 0; i < pages; i++) {
            UINT w, ht;
            double dx, dy;
            uint8_t *px = load_page(wic, dec, i, &w, &ht, &dx, &dy);
            BOOL ok = px && StartPage(dc) > 0 && draw_page(dc, px, w, ht, dx, dy) && EndPage(dc) > 0;
            free(px);
            if (!ok) {
                AbortDoc(dc);
                return fail("A page could not be printed. The job was cancelled.");
            }
        }
    }
    if (EndDoc(dc) <= 0) return fail("The job could not be finished.");
    say(printer);
    printf("-%d\n", job);
    return 0;
}

int wmain(int argc, WCHAR **argv)
{
    WCHAR *printer = NULL, *file = NULL, *out = NULL;
    int copies = 1;
    BOOL gray = FALSE;
    for (int i = 1; i < argc; i++) {
        BOOL more = i + 1 < argc;
        if (!wcscmp(argv[i], L"-L")) return list_printers();
        if (!wcscmp(argv[i], L"-J")) return list_jobs();
        if (!wcscmp(argv[i], L"-c") && more) return cancel_job(argv[i + 1]);
        if (!wcscmp(argv[i], L"-d") && more) printer = argv[++i];
        else if (!wcscmp(argv[i], L"-n") && more) copies = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"-o") && more) out = argv[++i];
        else if (!wcscmp(argv[i], L"-g")) gray = TRUE;
        else file = argv[i];
    }
    if (!printer || !file || copies < 1 || copies > 20) return fail("usage: printerrevived-print -L | -J | -c JOB | -d PRINTER [-n N] [-g] FILE");
    return print_file(printer, file, copies, gray, out);
}
