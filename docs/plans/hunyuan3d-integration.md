# Tencent Hy3D 3.6 в ноде 3D Generation — план

Статус: план готов, код не начат. Исследование: 2026-12-04.
Нода 3D Generation уже обновлена: коммиты `d44e731` (Tripo API v3, H3.5) и `e2a1cc4` (Flat UI, функции из React). Реализацию начинать от них.

## 1. API: Tencent LLM Service TokenHub, Hy3D 3.6

Источники:
- [Hy3D 3.6 API Guide](https://www.tencentcloud.com/document/product/1300/86390)
- [API Usage Instructions](https://www.tencentcloud.com/document/product/1300/78941)
- [Model list](https://www.tencentcloud.com/document/product/1300/78934)
- [Pricing](https://www.tencentcloud.com/document/product/1300/78937)

Страницы помечены как AI-Translated; спорные места сверять с китайской версией.

> Это **не** старый Tencent Cloud API (`hunyuan.intl…`, Action/Version, подпись TC3-HMAC-SHA256, SecretId/SecretKey).
> 3.6 работает через TokenHub: обычный REST, JSON с полями в snake_case и один API-ключ — по устройству почти как Tripo.

**Авторизация.** Заголовки `Authorization: Bearer <API_KEY>` и `Content-Type: application/json`. Ключ выдаётся в консоли TokenHub на странице API Key.

**Хосты (регион задаётся хостом):**

| Регион | Основной | Резервный |
|---|---|---|
| Singapore (global) | `https://tokenhub-intl.tencentcloudmaas.com` | `…maas.tech` |
| Guangzhou (CN) | `https://tokenhub.tencentcloudmaas.com` | `…maas.tech` |
| Silicon Valley (US) | `https://tokenhub-us.tencentcloudmaas.com` | `…maas.tech` |

**Submit** — `POST {host}/v1/api/3d/submit`:
- `model` — `"hy-3d-3.6"`. В том же API есть `hy-3d-3.1`, `hy-3d-express` и сервисные модели: `hy-3d-component`, `-format`, `-retopology`, `-rigging`, `-texture`, `-uv`.
- Вход: `prompt` (до 1024 символов) **или** `image_base64` / `image_url`. Prompt нельзя передать вместе с изображением.
  - `image_base64` — не больше 6 МБ после кодирования;
  - `image_url` — не больше 10 МБ;
  - стороны изображения 128–5000 px, форматы jpg, png, jpeg, webp.
- `multi_view_images[]` — `{view_type, view_image_url}`:
  - виды: `back`, `left`, `right`, `top`, `bottom`, `left_front`, `right_front`;
  - передний вид обязательно передаётся через `image_url`, и нужен хотя бы один вид кроме переднего;
  - форматы только jpg и png;
  - поле принимает **только URL**. Для мультивью с локальными файлами нужен хостинг изображений — это открытый вопрос, см. раздел 2.
- `generate_type`: `Normal` (по умолчанию, с текстурой) или `Geometry` (белая модель).
- `face_count`: 1 000 – 2 000 000, по умолчанию 2 000 000. `face_strict_mode` (bool) — точное число полигонов.
- `style` (только для текстового входа): `qinghuaci`, `china_style`, `sculpture`, `cartoon`, `cyberpunk`.
- Только для Normal:
  - `enable_pbr`;
  - `seam_less`;
  - `tex_res`: `2k`, `4k` (по умолчанию) или `8k`;
  - `tex_fmt`: png, jpeg (по умолчанию), jpg или webp;
  - `bake_lighting`;
  - `ao_strength` (0..1, только для мультивью).
- `result_format` — один из `stl`, `usdz`, `fbx`. Если не задан, приходят obj (zip) и glb в Normal или только glb в Geometry. **Для нас: не передавать, брать glb.**
- Ответ: `id` (живёт 24 ч), `request_id`, `status`.

**Query** — `POST {host}/v1/api/3d/query`, тело `{model, id}`:
- `status`: `queued`, `in_progress`, `completed`, `failed`;
- `data[]` = `{type: "glb"|"obj"…, url, preview_image_url}`;
- `created_at`, `completed_at`;
- срок жизни ссылок не указан — скачивать сразу;
- схема ошибок описана на странице [кодов ошибок](https://www.tencentcloud.com/document/product/1300/82348); её прочитать при реализации.

**Ограничения:**
- По умолчанию до 3 одновременных задач. В документации есть противоречивая фраза «следующую нельзя отправить, пока не закончена предыдущая» — проверить на практике.
- API отмены нет.

**Стоимость** (1 кредит = 0.02 USD, постоплата):

| Вход | Только геометрия | Геометрия + текстура |
|---|---|---|
| 1 изображение | 30 кредитов (0.60 $) | 70 кредитов (1.40 $) |
| Мультивью | 40 кредитов (0.80 $) | 100 кредитов (2.00 $) |

Цена текста в 3D для 3.6 отдельно не указана. Правило «за неудачные задачи не списывается» указано только для 3.1.

Дополнительно: в TokenHub есть и модели `tripo-3d-*`. В будущем Tripo можно вызывать через тот же ключ TokenHub, но в этот план это не входит.

## 2. Вопросы к пользователю

1. Регион или хост: Singapore (intl) по умолчанию?
2. **Мультивью требует URL изображений**, а не base64. Варианты:
   - (a) первая версия — только одно изображение и текст, мультивью позже;
   - (b) загружать виды на свой хостинг или в COS;
   - (c) проверить, не принимает ли `view_image_url` data-URI, на одном платном запросе с разрешения пользователя.

   Рекомендация — (a).
3. Нужны ли в первой версии `hy-3d-3.1` и `hy-3d-express`? У них могут быть другие параметры. Их страницы в TokenHub не читали.

## 3. Архитектура: одна нода, провайдеры

Что есть сейчас:
- `Services::TripoClient` вызывается напрямую из `GraphThreeDExecutors.cpp`, `CanvasThreeDActions.cpp` (запуск и отмена), `Batch3DExecutionService.cpp` и `GraphExecutionEngine.cpp` (отмена);
- модели Tripo — в `TripoModels.h`;
- ключи хранятся в `ApiKeyFields.h` / `SettingsPersistence.cpp` / `ApiKeysWindow.cpp`.

Номера строк могли сдвинуться после `d44e731` и `e2a1cc4`, при реализации найти места заново.

Целевая схема:
```
3D Generation node ──► ThreeDProvider (interface)
                          ├── TripoProvider    (обёртка над TripoClient, поведение без изменений)
                          └── TokenHub3DProvider (новый TokenHub3DClient, модели hy-3d-*)
```

- **`ThreeDProvider`** (`src/services/ThreeDProvider.h`) объявляет:
  - `id()`, `displayName()`, `hasCredentials()`;
  - `models()` и `capabilities(model)`: входы (текст, изображение, мультивью), PBR, диапазон числа полигонов, типы генерации, стили, разрешение текстур;
  - `startGeneration`, `resumeGeneration`, `cancelTask`.
- Запрос и результат общие для всех провайдеров:
  - запрос: изображение или виды, prompt, модель, PBR, число полигонов, тип генерации и параметры провайдера в `QVariantMap`;
  - результат: путь к скачанному GLB и к превью.
- Реестр `ThreeDProviders::get(id)`. Вызывающий код переходит с `TripoClient::instance()` на провайдер ноды.
- Тип ноды не меняется. В данные ноды добавляется поле `provider`; если его нет, используется `"tripo"`, поэтому старые проекты и Batch3D работают как раньше. Для resume хранится `{provider, remoteId}`.
- Отмены на сервере нет. «Отмена» только перестаёт опрашивать задачу; в UI предупреждение, что кредиты всё равно спишутся.

## 4. TokenHub3DClient

Файлы: `src/services/TokenHub3DClient.{h,cpp}`, `src/services/TokenHub3DModels.h`. Скелет как у `TripoClient`: `QNetworkAccessManager`, таблица генераций, опрос по `QTimer`.

1. Изображение:
   - файл → проверить стороны и размер;
   - при необходимости уменьшить до ≤ 5000 px и пережать в JPEG так, чтобы base64 был ≤ 6 МБ;
   - отправить как `image_base64`.
2. Отправить `submit` → получить `id` → опрашивать `query` каждые 4–5 с.
3. Статус `completed` → взять элемент `data` с `type == "glb"` → сразу скачать в папку результатов, как у Tripo. Превью — по `preview_image_url`.
4. Статус `failed` или HTTP-ошибка → показать код и сообщение из тела ответа вместе с `request_id`. Ошибки 401/403 перевести в понятный текст: «проверьте ключ TokenHub и регион».
5. Лимит одновременных задач или 429 → пауза с экспоненциальным ростом. В Batch3D для этого провайдера не больше 3 параллельных задач.
6. Тайм-аут около 15 минут, после него ошибка с `id`, чтобы задачу можно было возобновить. Основной хост не отвечает по сети → один повтор через резервный хост `.tech`.
7. Ключ не попадает в логи и URL.

`TokenHub3DModels.h`: `hy-3d-3.6` — «Hy3D 3.6», Recommended, модель по умолчанию. Остальные модели добавлять после чтения их страниц.

## 5. Настройки

В `ApiKeyFields` (вкладка Settings и окно API Keys) добавить блок «Tencent Hy3D (TokenHub)»:
- поле ключа в режиме пароля;
- выбор региона: Singapore, Guangzhou или Silicon Valley;
- ссылка на консоль API Key;
- кнопка «Проверить»: `query` с несуществующим `id`. Ответ «задача не найдена» значит ключ рабочий, 401 — неверный. Кредиты не тратятся.

Значения хранить в `QSettings` (`tokenhub_api_key`, `tokenhub_region`).

## 6. UI ноды

- Вверху переключатель провайдера: Tripo или Tencent Hy3D. Стиль — Flat, как в `e2a1cc4`.
- Параметры для Hy3D 3.6:
  - Model;
  - Normal или Geometry;
  - PBR;
  - число полигонов (1k–2M) с флажком «точно»;
  - разрешение текстур 2k, 4k или 8k;
  - Seamless;
  - Bake lighting;
  - Style — только для текстового входа.
- Набор полей строится по capabilities провайдера. Параметры, которые к выбранному провайдеру не относятся, скрываются.
- Входные порты общие. До отправки проверять: текст вместе с изображением — понятная ошибка; мультивью в первой версии — сообщение «пока не поддерживается для Hy3D».
- Прогресс неопределённый, показывает статус queued или in_progress и прошедшее время.
- Рядом с кнопкой Generate показывать ориентировочную цену: «≈70 кр. / $1.40».

## 7. Шаги (по коммиту на шаг)

1. `TokenHub3DClient` + `TokenHub3DModels.h` (submit, query, download), без UI. Проверка — бесплатный запрос `query` с выдуманным `id`.
2. `ThreeDProvider` + `TripoProvider` и перевод вызывающего кода на провайдер. Tripo должен работать как раньше.
3. `TokenHub3DProvider` и его регистрация.
4. Настройки: ключ, регион, кнопка «Проверить».
5. UI ноды: переключатель провайдера, параметры по capabilities, сохранение `provider`, resume, цена.
6. Batch3D: провайдер из ноды и лимит параллельных задач.
7. Одна реальная генерация 3.6 на лёгком изображении (около 70 кредитов, ≈1.40 $) — **только после явного согласия пользователя**.
8. Позже, отдельно: мультивью (после ответа на вопрос 2), `hy-3d-3.1` / `hy-3d-express`, сервисные модели (retopology, uv, rigging).

## 8. Риски

- Мультивью принимает только URL — поэтому в первой версии его нет.
- Противоречие в документации о параллельных задачах → обрабатывать ошибку лимита и не полагаться на ровно 3 задачи.
- Отмены нет → кредиты списываются, в UI об этом предупреждение.
- Срок жизни ссылок не указан → скачивать сразу.
- Документация переведена машиной → имена полей и значения сверять с китайской страницей при первом расхождении.
