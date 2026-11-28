# Segah — سه‌گاه

سه‌گاه نرم‌افزاری سبک برایِ ویندوز و مک‌او‌اس است که در ویندوز با رفتنِ ماوس رویِ تاریخ در تسکبار و در مک با کلیک یا رفتنِ ماوس رویِ تاریخ در نوارِ منو (Menu Bar)، تاریخِ خورشیدی و قمری و میلادی را برایِ روزِ جاری به همراهِ مناسبت‌هایِ آن روز نشان می‌دهد. همچنین اگر روزی تعطیلِ رسمی باشد اعلام می‌شود. داده‌ها از سایتِ time.ir گرفته می‌شود.

<p align="center">
  <img src="demo.png" alt="Segah Demo">
</p>

## دانلود

آخرین نسخه برنامه را می‌توانید از این صفحه دریافت کنید:  
[دانلود سه‌گاه](https://github.com/ayub-kokabi/segah/releases/latest)  

در صورت تمایل می‌توانید برنامه را خودتان کامپایل کنید.

### نصب در مک‌او‌اس (macOS)

- فایل `.dmg` را باز کنید و `Segah.app` را به پوشه `Applications` بکشید.
- سه‌گاه بدون نیاز به دسترسی اضافه (مانند Accessibility) در نوارِ منو اجرا می‌شود. با کلیک چپ یا رفتنِ ماوس روی آن کارتِ تاریخ باز می‌شود و با کلیک راست می‌توانید تنظیماتی مانند اجرای خودکار هنگام ورود (`Start at Login`)، نحوه نمایش در نوارِ منو و باز شدن با هاور (`Open on Hover`) را تغییر دهید.
- ظاهر برنامه به‌صورت خودکار با حالت روشن/تاریک (`Light/Dark Mode`)، شفافیت پس‌زمینه دسکتاپ و رنگ اصلیِ (`Accent Color`) تنظیمات مک‌او‌اس هماهنگ می‌شود.
- اگر نسخه بدون امضای Apple Developer ID را اجرا می‌کنید و مک‌او‌اس هشدار امنیتی نشان داد، از مسیر `System Settings → Privacy & Security → Open Anyway` برنامه را مجاز کنید یا در ترمینال اجرا کنید:

```bash
xattr -cr /Applications/Segah.app
```

## کامپایل برنامه

### ویندوز

پیش‌نیازها:

- Windows 11
- Visual Studio Build Tools (workload Desktop development with C++), MSVC x64
- [xmake](https://xmake.io) version 3+

```powershell
xmake
# build\windows\x64\release
```

### مک‌او‌اس (macOS)

پیش‌نیازها:

- macOS 13 (Ventura) یا جدیدتر (Apple Silicon و Intel)
- Xcode Command Line Tools (`xcode-select --install`)

ساخت نسخه Universal (`arm64` + `x86_64`)، اجرای تست‌ها و ساخت فایل `.dmg`:

```bash
./scripts/build-macos.sh --test --dmg
# build/macos/Segah.app
# build/macos/Segah-1.0.0-macos-universal.dmg
```

در صورت نصب بودن [xmake](https://xmake.io) نیز می‌توانید از همان دستور استفاده کنید:

```bash
xmake
# build/macosx/<arch>/release/Segah.app
```
