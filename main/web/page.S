// The web page, made by web/ (npm run build) and compressed.
    .section .rodata
    .global page_start
    .global page_end
page_start:
    .incbin "page.html.gz"
page_end:
#ifdef __linux__
    .section .note.GNU-stack, "", @progbits
#endif
