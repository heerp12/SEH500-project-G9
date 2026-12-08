# Generative AI Usage Declaration

**Project:** SEH500 K64F scalar-field monitoring node (Group 9)
**Tool:** Claude (Anthropic)

## How AI was used

- **Code files:** Claude drafted the source and host files that carry the notice "AI notice: drafted with Claude (Anthropic)" in their headers. This includes `source/idw/idw_ref.c`, `source/SEH500-project.c` and the Python files in `host/`. The authors reviewed these files.
- **Assembly file:** For `source/idw/idw3d.S`, Claude drafted only the comments. The assembly instructions were written by the authors.
- **Exception:** `source/semihost_hardfault.c` is NXP SDK code (BSD-3-Clause), not written by the authors, and has no AI notice.
- **Report:** Claude checked and edited the wording and layout of the final report.
- **Checks:** Claude checked the report's tables and figures against the measured output.
- **Figures:** Claude created Figures 2 and 3 from the measured values (timing, RAM use and hot-spot trial positions).
