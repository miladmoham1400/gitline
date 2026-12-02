# شروع کار روی GitLane

هر عضو و دستیارش از این فایل شروع کند. [وضعیت پروژه](STATUS.md) صاحب نوبت، آخرین تحویل و قدم بعدی را نشان می‌دهد. [تسک‌ها](docs/tasks.md) محدوده و پذیرش هر شناسه را دارند. [سند محصول](docs/product-spec.md) پیش‌نویس مرجع است. پیشنهادها و بندهای تصمیم‌گیری آن در [تصمیم‌ها](docs/decisions.md) پیگیری می‌شوند.

## نصب و شروع

برای نوبت نخست Git و یک ویرایشگر کافی است. در ریشهٔ مخزن این دستورها را بزنید:

    git --version
    git status -sb
    git remote -v
    git log -5 --oneline

تا قبل از نخستین commit، خطای git log طبیعی است. اگر origin موجود است با git fetch origin آخرین وضعیت شاخهٔ مشترک را بررسی کنید. قبل از شروع باید آخرین تحویل را داشته باشید. تغییرات محلی نفر قبلی را حفظ و با او هماهنگ کنید.

برای پیاده‌سازی، ابزارهای مورد انتظار کامپایلر C++20، CMake، Qt 6 با Qt Quick و ابزار تست، ابزار مدیریت وابستگی، libgit2 و Git سیستم هستند. GL-001 انتخاب‌ها را قطعی می‌کند. GL-002 نسخه‌ها و دستورهای نصب، ساخت و تست هر سیستم‌عامل را همین‌جا ثبت می‌کند. QtKeychain و ابزارهای بسته‌بندی در تسک‌های مربوط اضافه می‌شوند.

## Graphify (optional)

Graphify helps contributors and AI assistants explore code structure and dependencies. Install the tested CLI version once per workstation:

    pipx install graphifyy==0.9.72
    graphify --version

To install its Codex skill, run:

    graphify install --platform codex

From the repository root, ask the assistant to run the Graphify skill to generate the initial graph. Once code is present, refresh the code graph and query it with:

    graphify update .
    graphify query "Where is the Git write queue implemented?"

Use the skill for semantic updates to documents. Check graph findings against the current source, and use [STATUS.md](STATUS.md) for task ownership and progress. Generated files in graphify-out/ stay local. The tool is optional for contributors and is separate from application builds, CI, and installers.

## گرفتن نوبت و ادامهٔ کار

1. نوبت را با تیم هماهنگ کنید. شناسه، تحویل اخیر، تاریخچهٔ Git و فایل‌های مرتبط را بخوانید. اگر تسک فعال دارید، از قدم بعدی همان تسک ادامه دهید. اگر تسک صاحب دیگری دارد، تحویل صریح لازم است. اگر BLOCKED است، ابتدا مانع همان تسک را پیگیری کنید.
2. در نبود تسک فعال، اولین TODO با وابستگی‌های DONE را بردارید. قبل از تغییر کد، آن را در STATUS.md به IN_PROGRESS ببرید و مسئول، شاخه و قدم بعد را ثبت کنید. مالکیت را از کانال مشترک تیم هم اعلام کنید. فایل وضعیت در یک checkout محلی به‌تنهایی بین اعضا قفل ایجاد نمی‌کند.
3. قبل از ساخت فایل یا قابلیت، پیاده‌سازی و تست موجود و آخرین تحویل را بررسی کنید. فقط محدودهٔ تسک فعال را جلو ببرید. نیاز خارج از محدوده را با یک شناسهٔ جدید و وابستگی مشخص ثبت کنید.
4. هنگام توقف، فایل‌ها، دستورها و نتایج واقعی، کار باقیمانده، مانع و اولین قدم جلسهٔ بعد را در وضعیت بنویسید. پیشرفت قابل‌تحویل را commit کنید و طبق روند تیم در شاخهٔ مشترک در دسترس نفر بعد قرار دهید. در صورت وجود، شناسهٔ commit پیشرفت را ثبت کنید.
5. برای DONE، معیارهای پذیرش را با شواهد بررسی کنید، وضعیت و آخرین تحویل را به‌روز کنید و تسک فعال را آزاد کنید. تست اجرا‌نشده را با علت ثبت و معیار مربوط را باز نگه دارید. اگر کار نیمه‌تمام است، همان شناسه را همراه با قدم بعدی تحویل دهید.

## قواعد پیاده‌سازی

- رابط QML از ViewModel استفاده می‌کند. Git و شبکه بیرون از مسیر UI اجرا می‌شوند.
- عملیات نوشتن از صف همان مخزن عبور می‌کند. قبل از عمل مخرب بازیابی باید عملی و آزموده باشد. backup ref تاریخچهٔ commit را نگه می‌دارد. حفظ index و worktree جداگانه بررسی می‌شود.
- طراحی، پاسخ‌گویی و حجم بسته از نخستین build اندازه‌گیری می‌شوند. تغییر قابل‌مشاهدهٔ UI را روی پنجرهٔ کوچک، keyboard focus و حالت‌های خالی، خطا و بارگذاری بررسی کنید.
