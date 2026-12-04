# Tencent HY 3D (Hunyuan 3D) в ноде 3D Generation — план

Статус: план, код не начат. Дата исследования: 2026-12-04.
Начинать после того, как сессия обновления ноды 3D Generation (Flat UI, сверка с React, модели Tripo) закоммитит свою работу: обе задачи меняют одни и те же файлы.

## 1. Что известно об API (по документации Tencent Cloud)

Источники: [SubmitHunyuanTo3DProJob](https://www.tencentcloud.com/document/product/1284/75540),
[QueryHunyuanTo3DProJob](https://www.tencentcloud.com/document/product/1284/75541),
[SubmitHunyuanTo3DRapidJob](https://www.tencentcloud.com/document/product/1284/75976),
[API Category](https://www.tencentcloud.com/document/product/1284/75531),
[Quick Start](https://www.tencentcloud.com/document/product/1284/75287),
[Common Params](https://www.tencentcloud.com/document/api/1284/75534).

**Протокол** — стандартный Tencent Cloud API 3.0:
- `POST /`, тело — JSON.
- Заголовки: `X-TC-Action`, `X-TC-Version`, `X-TC-Region`, `X-TC-Timestamp`, `Authorization`.
- Подпись `TC3-HMAC-SHA256`: `SignedHeaders=content-type;host`; секреты — SecretId и SecretKey.
- Расхождение часов больше 5 минут — ошибка подписи.

**Два варианта эндпоинта в документации** — это главная неясность:

| Продукт в доке | Host | Version | Service в подписи |
|---|---|---|---|
| Tencent HY (1284) | `hunyuan.intl.tencentcloudapi.com` | `2023-09-01` | `hunyuan` |
| Tencent HY 3D Global (1281) / SDK `ai3d/v20250513` | `ai3d.intl.tencentcloudapi.com` (Китай: `ai3d.tencentcloudapi.com`) | `2025-05-13` | `ai3d` |

Имена Action в обоих вариантах одинаковые. Host, Version и service нужно сделать настройкой. Какой из вариантов работает с аккаунтом пользователя, проверяется бесплатным `Query…` с выдуманным JobId: ошибка авторизации означает неверные ключи, «job not found» — что ключи верные.

**Регион**: `ap-singapore` по умолчанию, ещё `eu-frankfurt`, `na-siliconvalley`, `ap-guangzhou` и т. д. Сделать выбором в настройках.

**Pro: `SubmitHunyuanTo3DProJob` → `JobId`** (JobId живёт 24 ч). Лимиты: 3 параллельные задачи, 20 запросов в секунду. Параметры:
- `Model` — документированы только `"3.0"` (по умолчанию) и `"3.1"`. **Версия 3.6 в документации не найдена** (ни на intl, ни в истории изменений). При 3.1 недоступны LowPoly и Sketch.
- `Prompt` — до 1024 символов. Либо `Prompt`, либо `ImageBase64`/`ImageUrl`, но не оба сразу.
- `ImageBase64` / `ImageUrl` — jpg, png, jpeg или webp; стороны 128–5000 px; до 8 МБ после кодирования (рекомендуется до ~6 МБ).
- `MultiViewImages[]` — `{ViewType, ViewImageUrl|ViewImageBase64}`, ViewType: `left`, `right`, `back`; только в 3.1 ещё `top`, `bottom`, `left_front`, `right_front`.
- `EnablePBR` (bool, по умолчанию false).
- `FaceCount` — 3000–1500000, по умолчанию 500000.
- `GenerateType` — `Normal` (с текстурой), `LowPoly`, `Geometry` (белая модель, только GLB, PBR игнорируется).
- `PolygonType` — `triangle` / `quadrilateral`, только для LowPoly.

**`QueryHunyuanTo3DProJob(JobId)`** возвращает:
- `Status`: `WAIT`, `RUN`, `FAIL`, `DONE`;
- `ErrorCode` и `ErrorMessage`;
- `ResultFile3Ds[]` = `{Type, Url, PreviewImageUrl}`. Url живёт 24 часа — скачивать сразу.

**Rapid: `SubmitHunyuanTo3DRapidJob`** — быстрый режим:
- 1 параллельная задача;
- Prompt до 200 символов;
- `ResultFormat`: OBJ, GLB, STL, USDZ, FBX, MP4, GIF;
- `EnablePBR`, `EnableGeometry`;
- без `Model`, `FaceCount` и мультивью.

Результат читается через `QueryHunyuanTo3DRapidJob`. Его страницу не читали — поля ответа сверить при реализации.

Прогресса в процентах API не отдаёт, только статус: прогресс в ноде будет неопределённым (WAIT, потом RUN).

Есть и другие задачи — Part, SmartTopology, AutoRigging, TextureEdit, UV, Convert3DFormat. В этот план они не входят.

## 2. Открытые вопросы к пользователю (до старта)

1. **Идентификатор модели 3.6.** В доке есть только `3.0` и `3.1`. Где виден 3.6 — консоль, API Explorer, письмо? Какую строку `Model` он принимает (`"3.6"`?) и на каком host/Version. Без этого 3.6 добавляется как «неподтверждённый» пункт, который сам API может отклонить.
2. **Аккаунт.** Международный (intl) или китайский? Какой регион?
3. **Ключи.** У Tencent Cloud это пара SecretId + SecretKey (CAM, политика `QcloudAI3DFullAccess`), а не один ключ.
4. **Rapid.** Нужен ли быстрый режим в первой версии, или достаточно Pro?

## 3. Архитектура: одна нода, несколько провайдеров

Сейчас:
- `Services::TripoClient` (`src/services/TripoClient.*`) — синглтон, который вызывают напрямую `GraphThreeDExecutors.cpp:145`, `CanvasThreeDActions.cpp:228/294`, `Batch3DExecutionService.cpp:126` и `GraphExecutionEngine.cpp:68` (отмена).
- Список моделей лежит в `src/services/TripoModels.h`.
- Ключи хранятся в `ApiKeyFields.h` / `SettingsPersistence.cpp` / `ApiKeysWindow.cpp` (QSettings `tripo_api_key`).

Цель:
```
3D Generation node ──► ThreeDProvider (interface)
                          ├── TripoProvider   (обёртка над TripoClient, поведение без изменений)
                          └── HunyuanProvider (новый HunyuanClient)
```

**Интерфейс `Services::ThreeDProvider`** (`src/services/ThreeDProvider.h`):
- `id()`, `displayName()`, `hasCredentials()`;
- `models()` — список `{id, label, badge, caps}`;
- `capabilities(model)` — режимы (text, image, multiview и какие виды), PBR, FaceCount min/max, типы генерации, LowPoly и Quad;
- `startGeneration(GenerateRequest, progressCb, doneCb) -> localId`;
- `resumeGeneration(remoteId, …)`, `cancelTask(localId)`.

Общие `GenerateRequest` и `TaskResult` нейтральны к провайдеру: путь к изображению или виды, prompt, модель, PBR, faceLimit, тип генерации; на выходе — путь к скачанному GLB и превью.

**Реестр** `ThreeDProviders::get(id)`. Все места, которые сейчас вызывают `TripoClient::instance()`, переходят на провайдер ноды.

**Совместимость:**
- Тип ноды не меняется.
- В данные ноды добавляется поле `provider`. Если его нет, используется `"tripo"`, поэтому старые проекты и пакетные задачи открываются как раньше.
- Для resume сохранять пару `{provider, remoteId}`.

**Отмена:** у Hunyuan нет API отмены. «Отмена» перестаёт опрашивать задачу и помечает её отменённой; на сервере задача доработает и спишет кредиты. В UI предупредить об этом в подсказке.

## 4. HunyuanClient

Файлы: `src/services/HunyuanClient.{h,cpp}`, `src/services/HunyuanModels.h`, `src/services/TencentCloudSigner.{h,cpp}`.

**`TencentCloudSigner`** — чистая функция без сети:
- на входе `(secretId, secretKey, service, host, action, version, region, timestamp, payload)`, на выходе заголовки;
- формула TC3-HMAC-SHA256 по документации: canonical request → string to sign → `kDate=HMAC("TC3"+key, date)` → `kService` → `kSigning` → hex-подпись;
- реализация на `QCryptographicHash` и `QMessageAuthenticationCode` (SHA256), без OpenSSL;
- проверить на примере из документации Tencent (там есть эталонная подпись) — один маленький юнит-тест, этот тест прошу явно.

**`HunyuanClient`** — тот же скелет, что у TripoClient (`QNetworkAccessManager`, таблица генераций, опрос по `QTimer`):
1. Изображение: файл → проверить размер и стороны → при необходимости уменьшить до ≤ 5000 px и пережать в JPEG, чтобы влезть в ~6 МБ → `ImageBase64`. Загрузка на внешний хостинг не нужна.
2. Мультивью: передний вид идёт в `ImageBase64`, `left`/`right`/`back` — в `MultiViewImages`. Виды `top`/`bottom`/`left_front`/`right_front` — только при модели 3.1+.
3. `Submit…ProJob` → `JobId` → опрос `Query…ProJob` каждые 3–5 с, с учётом лимита 20 запросов в секунду и 3 параллельных задач. При ошибке лимита — экспоненциальная пауза.
4. `DONE` → выбрать файл с `Type` GLB (если GLB нет — OBJ или ZIP и разобрать) → сразу скачать в папку результатов, как у Tripo, плюс `PreviewImageUrl` как превью.
5. `FAIL` → показать `ErrorCode: ErrorMessage` как есть. Ошибки авторизации и подписи (`AuthFailure.*`) перевести в понятный текст: «проверьте SecretId/SecretKey и регион».
6. Тайм-аут задачи — около 15 минут, потом ошибка с JobId, чтобы задачу можно было возобновить.

**`HunyuanModels.h`:**
- `3.0` — Stable;
- `3.1` — Recommended (больше видов, без LowPoly);
- `3.6` — только после подтверждения id (вопрос 1); до этого отмечен «unverified» и скрыт за настройкой.

Ограничения моделей (LowPoly, виды) — в таблице capabilities, а не if-ами в UI.

## 5. Настройки и ключи

В `ApiKeyFields` (Settings и окно API Keys) — блок «Tencent HY 3D»:
- поля SecretId и SecretKey (оба в режиме пароля);
- выбор региона;
- выбор эндпоинта: `ai3d 2025-05-13` / `hunyuan 2023-09-01`;
- ссылка на консоль CAM;
- кнопка «Проверить»: бесплатный Query с несуществующим JobId, кредиты не тратятся.

Хранение — `QSettings`, как у остальных ключей. Ключи не логировать, в URL и логах маскировать.

## 6. UI ноды 3D Generation

- Вверху ноды переключатель провайдера: Tripo / Tencent HY 3D. Он в том же Flat-стиле, что обновлённая нода.
- Список моделей и параметры строятся по capabilities выбранного провайдера:
  - Hunyuan: Model, тип генерации (Normal, LowPoly, Geometry), PBR, FaceCount (3k–1.5M), Polygon type для LowPoly, Rapid (если войдёт).
  - Скрываются опции, которых у провайдера нет: у Tripo — texture quality и seeds; у Hunyuan их нет.
- Входные порты (изображение, мультивью, текст) остаются общими. Если подключено то, что провайдер не поддерживает, — ясное сообщение до отправки (например, Prompt вместе с изображением в Pro).
- Прогресс: неопределённый индикатор со статусом WAIT/RUN и прошедшим временем.
- Без ключей кнопка Generate неактивна, а подсказка ведёт в настройки ключей.

## 7. Шаги реализации (по коммиту на шаг)

1. `TencentCloudSigner` + тест на эталонном примере подписи из документации.
2. `HunyuanClient` + `HunyuanModels.h` (Pro: submit, query, download), без UI. Проверить бесплатным Query с выдуманным JobId.
3. `ThreeDProvider` + `TripoProvider` (обёртка, поведение Tripo без изменений) и перевод вызывающего кода с `TripoClient::instance()` на провайдер. Проверка: генерация Tripo работает как раньше, но реальную генерацию запускать только с разрешения пользователя.
4. `HunyuanProvider` + регистрация.
5. Настройки ключей, региона и эндпоинта, кнопка «Проверить».
6. UI ноды: переключатель провайдера и параметры по capabilities; сохранение `provider` в данных ноды; resume.
7. Batch3D (`Batch3DExecutionService`): провайдер берётся из ноды или пакета.
8. (Опционально) Rapid-режим.
9. Одна реальная генерация на лёгком изображении — **только после явного согласия пользователя** (тратит кредиты).

## 8. Риски

- Модель 3.6 может требовать другой Version или host, чем 3.0/3.1 → host, Version и Model сделать настраиваемыми.
- Нет отмены на сервере → честное предупреждение в UI.
- Ссылки на результат живут 24 часа → скачивать сразу после DONE.
- Лимит 3 параллельных задач (Rapid — 1) → в Batch3D ограничить параллельность для Hunyuan.
- Base64 до ~6–8 МБ → уменьшать и пережимать изображение перед отправкой.
