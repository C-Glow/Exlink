#pragma once

#include "app/app.h"

/** @brief 新建 2048 App 实例；规则在 domain/game2048，本 App 只负责界面与输入。 */
App* game2048_create();
