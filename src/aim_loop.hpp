#pragma once
#include <memory>

#include "input.hpp"
#include "runtime.hpp"

// حلقة التصويب (تعمل في خيط منفصل). ترجّع 0 عند الإيقاف، أو غير صفر عند خطأ فادح.
int runAimLoop(Runtime& rt, std::unique_ptr<InputBackend> input);
