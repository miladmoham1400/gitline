# Third-party components in the GL-003 test AppImage

- Qt 5.14.2 Qt Base and Qt Declarative are dynamically linked. The source for this SDK release is available in the [Qt source archive](https://download.qt.io/archive/qt/5.14/5.14.2/single/). The corresponding component license texts are in that source archive. The test image can be extracted to replace its shared libraries.
- ICU 56.1 is included from the Qt 5.14.2 Linux SDK. Its [license and third-party notices](https://github.com/unicode-org/icu/blob/release-56-1/icu4c/LICENSE) apply.
- libgit2 1.9.7 is dynamically linked and built from revision `49e408b3208bc3093757a1c2db938d3590f3f412`. The [corresponding source](https://github.com/libgit2/libgit2/tree/49e408b3208bc3093757a1c2db938d3590f3f412) includes the GPLv2 license with linking exception and bundled dependency notices.
- The [AppImage runtime](https://github.com/AppImage/type2-runtime/tree/20251108) comes from the 20251108 type-2 release.

This internal test package is used for size and startup verification. GL-017 and GL-033 own public release checks for notices, corresponding-source provision, and relinking or replacement obligations.
