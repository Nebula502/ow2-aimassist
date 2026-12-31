#pragma once
#include <string>

// أداة تحقق/تحديث الأوفستات (CLI فقط، بدون GUI).
// ترجع -1 إذا لم يوجد أمر CLI في سطر الأوامر (يكمل البرنامج وضعه العادي).
// وإلا ترجع كود الخروج (0 = نجاح، غير صفر = يوجد FAIL).
int runOffsetsCli(int argc, wchar_t** argv);

// التقاط المخرجات (تستخدمه واجهة ow2_offsets GUI): كل vout يُجمع في مخزن مؤقت.
void verifierBeginCapture();
std::string verifierEndCapture();
