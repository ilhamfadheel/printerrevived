# Use your scanner and printer from an AI agent

PrinterRevived has an [MCP](https://modelcontextprotocol.io) server built in, so an AI agent on the same computer can scan, save and
print. Install PrinterRevived as usual; there is nothing else to download.

## Connect it

**Claude Code** on a Mac:

```bash
claude mcp add --scope user printerrevived -- /Applications/PrinterRevived.app/Contents/MacOS/PrinterRevived --mcp
```

**Other apps** that take a JSON configuration, such as Claude Desktop or Cursor:

```json
{
  "mcpServers": {
    "printerrevived": {
      "command": "/Applications/PrinterRevived.app/Contents/MacOS/PrinterRevived",
      "args": ["--mcp"]
    }
  }
}
```

On Windows the command is `C:\\Users\\YOU\\AppData\\Local\\Programs\\PrinterRevived\\PrinterRevived.exe`, with your own user name, unless you
chose another folder while installing. JSON needs the doubled backslashes.

To try it without a scanner, add `"--demo"` after `"--mcp"`. The scanner and printer are then pretend ones.

Then ask for something like *"Scan the letter on my scanner and save it to my desktop as a PDF."*

## What an agent can do

| Tool | What it does |
|---|---|
| `list_scanners` | Lists connected scanners |
| `scan_page` | Scans one page and keeps it until it is saved. Shows it to the agent only if asked |
| `save_scan` | Saves pages as one PDF, or as JPEG, PNG or TIFF. Can rotate and whiten them |
| `list_printers` | Lists printers and their state |
| `print_file` | Prints a file, up to 20 copies |
| `list_print_jobs`, `cancel_print_job` | Shows and cancels waiting jobs |

On a Mac it prints PDFs, pictures and plain text, on any printer set up in System Settings. On Windows it prints pictures only.

## Privacy and safety

- A scan shows whatever is on the glass. Its picture goes to the agent, and so to the company that runs the AI model, **only**
  when the agent sets `show_page`. Otherwise it stays on your computer.
- PrinterRevived never replaces an existing file, and can only write PDF, JPEG, PNG and TIFF files.
- Scanning and printing are marked as actions, not as reading, so that apps can ask you first. Whether they ask is up to the
  app. Think twice before choosing "always allow" for `print_file`.
- If you cancel, or the agent's app closes, the scanner stops.
- The server talks only to the program that started it. It opens no network port.

## If something goes wrong

- **The scanner is busy:** close the PrinterRevived window or other scanning software; only one program can use the scanner at a time.
- **The app gives up during a long scan:** use 300 dpi or less, or raise the app's MCP time limit. An old lamp can need a minute
  to warm up.
