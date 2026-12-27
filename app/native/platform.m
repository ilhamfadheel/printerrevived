/* macOS: the few things Blood's standard library has no call for. See platform_win.c for Windows. */
#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <mach-o/dyld.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static NSString *text_of(const uint8_t *s, size_t n)
{
    return [[NSString alloc] initWithBytes:s length:n encoding:NSUTF8StringEncoding];
}

/* Writes the full path of this executable as UTF-8 and returns its length, or 0. */
uint64_t scanapp_exe_path(uint8_t *out, size_t cap)
{
    char path[4096], real[4096];
    uint32_t size = sizeof path;
    if (_NSGetExecutablePath(path, &size) != 0 || !realpath(path, real)) return 0;
    size_t len = strlen(real);
    if (len > cap) return 0;
    memcpy(out, real, len);
    return len;
}

/* 1 if reading standard input would not wait: there is data, or the other side hung up. */
int64_t scanapp_stdin_waiting(void)
{
    struct pollfd p = { 0, POLLIN, 0 };
    return poll(&p, 1, 0) > 0;
}

/* The app bundle carries the icon. */
void scanapp_set_icon(void) {}

/* Asks where to save. Returns the length of the UTF-8 path, 0 if cancelled, -1 if it failed. */
int64_t scanapp_save_dialog(const uint8_t *name, size_t name_len, const uint8_t *ext, size_t ext_len,
                            uint8_t *out, size_t cap)
{
    @autoreleasepool {
        if (NSApp == nil || ![NSThread isMainThread]) return -1;
        NSSavePanel *panel = [NSSavePanel savePanel];
        panel.canCreateDirectories = YES;
        NSString *suggested = text_of(name, name_len);
        if (suggested) panel.nameFieldStringValue = suggested;
        UTType *type = [UTType typeWithFilenameExtension:text_of(ext, ext_len) ?: @""];
        if (type) panel.allowedContentTypes = @[type];
        if ([panel runModal] != NSModalResponseOK) return 0;
        const char *path = panel.URL.path.UTF8String;
        size_t len = path ? strlen(path) : 0;
        if (len == 0 || len > cap) return -1;
        memcpy(out, path, len);
        return (int64_t)len;
    }
}

void scanapp_reveal(const uint8_t *path, size_t len)
{
    @autoreleasepool {
        NSString *p = text_of(path, len);
        if (p) [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[[NSURL fileURLWithPath:p]]];
    }
}
