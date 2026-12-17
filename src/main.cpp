#include <Geode/Geode.hpp>
#include 
#include 
#include 
#include 
using namespace geode::prelude;
struct Snowflake {
CCSprite* sprite = nullptr;
CCPoint pos, vel;
float baseRadius, phase, opacity, lifeTimer = 0.0f;
bool landed = false;
};
struct ButtonCollider {
CCRect box;
bool isCircle = false;
CCPoint center;
float radius = 0.0f;
};
static CCTexture2D* getSnowTexture() {
static CCTexture2D* tex = nullptr;
if (tex) return tex;
const int size = 32;
std::vector<uint8_t> data(size * size * 4, 0);
float c = (size - 1) * 0.5f, maxD = size * 0.5f;
for (int y = 0; y < size; ++y) {
for (int x = 0; x < size; ++x) {
float dist = std::hypot(x - c, y - c) / maxD;
float a = std::clamp(1.0f - std::pow(dist, 2.2f), 0.0f, 1.0f);
int i = (y * size + x) * 4;
data[i] = data[i + 1] = data[i + 2] = 255;
data[i + 3] = static_cast<uint8_t>(a * 255.0f);
}
}
tex = new CCTexture2D();
tex->initWithData(data.data(), kCCTexture2DPixelFormat_RGBA8888, size, size, CCSize(size, size));
return tex;
}
class SnowLayer : public CCLayer {
protected:
std::vector m_flakes;
std::vector m_colliders;
std::vector m_blockedZones;
std::mt19937 m_rng;
bool init() override {
if (!CCLayer::init()) return false;
this->setTouchEnabled(false);
this->setKeypadEnabled(false);
m_rng.seed(std::random_device{}());
syncFlakeCount(static_cast(Mod::get()->getSettingValue<int64_t>("flake-count")), true);
this->scheduleUpdate();
return true;
}
float randF(float a, float b) { return std::uniform_real_distribution(a, b)(m_rng); }
void spawnFlake(Snowflake& f, bool randomY = false) {
auto win = CCDirector::sharedDirector()->getWinSize();
f.pos = {randF(0.0f, win.width), randomY ? randF(0.0f, win.height) : win.height + randF(5.0f, 40.0f)};
f.baseRadius = randF(2.0f, 3.8f);
f.vel = {randF(-8.0f, 8.0f), -randF(35.0f, 80.0f)};
f.phase = randF(0.0f, 6.28f);
f.opacity = randF(0.65f, 0.95f);
f.landed = false;
f.lifeTimer = 0.0f;
}
void syncFlakeCount(int count, bool randomY = false) {
size_t target = static_cast<size_t>(std::max(0, count));
while (m_flakes.size() < target) {
Snowflake f;
f.sprite = CCSprite::createWithTexture(getSnowTexture());
this->addChild(f.sprite);
spawnFlake(f, randomY);
m_flakes.push_back(f);
}
if (m_flakes.size() > target) {
for (size_t i = target; i < m_flakes.size(); ++i)
if (m_flakes[i].sprite) m_flakes[i].sprite->removeFromParent();
m_flakes.resize(target);
}
}
bool isTextOnlyButton(CCMenuItem* btn) {
if (typeinfo_cast<CCMenuItemLabel*>(btn)) return true;
auto ch = btn->getChildren();
if (!ch) return true;
for (unsigned int i = 0; i < ch->count(); ++i) {
auto c = static_cast<CCNode*>(ch->objectAtIndex(i));
if (typeinfo_cast<CCSprite*>(c) || typeinfo_cast<ButtonSprite*>(c)) return false;
}
return true;
}
void scanScene(CCNode* node, bool& inGame, bool& isPaused, bool inPopup) {
if (!node || !node->isVisible() || node == this) return;
bool isGameNode = (typeinfo_cast<PlayLayer*>(node) || typeinfo_cast<LevelEditorLayer*>(node));
if (isGameNode) inGame = true;
if (typeinfo_cast<PauseLayer*>(node) || typeinfo_cast<EditorPauseLayer*>(node)) isPaused = true;
if (auto list = typeinfo_cast<GJListLayer*>(node)) {
CCPoint p = list->convertToWorldSpace(CCPointZero);
CCSize s = list->getContentSize();
float w = s.width * std::abs(list->getScaleX()), h = s.height * std::abs(list->getScaleY());
m_blockedZones.push_back(CCRect(p.x + 12.0f, p.y + 10.0f, w - 24.0f, h - 28.0f));
inPopup = true;
}
if (typeinfo_cast<TableView*>(node) || typeinfo_cast<CCScrollLayerExt*>(node)) inPopup = true;
if (!isGameNode && !inPopup) {
if (auto btn = typeinfo_cast<CCMenuItem*>(node)) {
if (btn->isEnabled() && !isTextOnlyButton(btn)) {
CCSize s = btn->getContentSize();
float w = s.width * std::abs(btn->getScaleX()), h = s.height * std::abs(btn->getScaleY());
if (w > 12.0f && h > 12.0f && w < 250.0f && h < 250.0f) {
CCPoint p = btn->convertToWorldSpace(CCPointZero);
ButtonCollider col{CCRect(p.x, p.y, w, h)};
if (w / h >= 0.85f && w / h <= 1.15f) {
col.isCircle = true;
col.center = {p.x + w * 0.5f, p.y + h * 0.5f};
col.radius = std::min(w, h) * 0.46f;
}
m_colliders.push_back(col);
}
}
}
}
if (auto ch = node->getChildren()) {
for (unsigned int i = 0; i < ch->count(); ++i) {
auto c = static_cast<CCNode*>(ch->objectAtIndex(i));
if (isGameNode && !typeinfo_cast<PauseLayer*>(c) && !typeinfo_cast<EditorPauseLayer*>(c)) continue;
scanScene(c, inGame, isPaused, inPopup);
}
}
}
void update(float dt) override {
if (dt > 0.1f) dt = 0.1f;
auto scene = this->getParent();
if (!scene || !Mod::get()->getSettingValue("enabled")) {
for (auto& f : m_flakes) if (f.sprite) f.sprite->setVisible(false);
return;
}
bool inGame = false, isPaused = false;
m_colliders.clear();
m_blockedZones.clear();
scanScene(scene, inGame, isPaused, false);
if (inGame && !isPaused) {
for (auto& f : m_flakes) if (f.sprite) f.sprite->setVisible(false);
return;
}
auto mod = Mod::get();
syncFlakeCount(static_cast(mod->getSettingValue<int64_t>("flake-count")), false);
float speed = static_cast(mod->getSettingValue("fall-speed"));
float sizeM = static_cast(mod->getSettingValue("flake-size"));
auto win = CCDirector::sharedDirector()->getWinSize();
for (auto& f : m_flakes) {
if (!f.sprite) continue;
float r = f.baseRadius * sizeM;
if (!f.landed) {
f.phase += dt * 2.5f * speed;
float prevY = f.pos.y;
f.pos.x += (f.vel.x + std::sin(f.phase) * 16.0f) * dt * speed;
f.pos.y += f.vel.y * dt * speed;
for (const auto& col : m_colliders) {
if (col.isCircle && f.pos.y >= col.center.y) {
float dx = f.pos.x - col.center.x, dy = f.pos.y - col.center.y;
float tr = col.radius + r * 0.3f;
if (dx * dx + dy * dy <= tr * tr && std::abs(dx) <= col.radius * 0.88f) {
f.pos.y = col.center.y + std::sqrt(std::max(0.0f, tr * tr - dx * dx));
f.landed = true;
f.lifeTimer = randF(2.0f, 4.5f);
break;
}
} else if (!col.isCircle) {
float top = col.box.getMaxY() - 2.0f;
if (f.pos.x >= col.box.getMinX() + 3.0f && f.pos.x <= col.box.getMaxX() - 3.0f && prevY >= top && f.pos.y <= top) {
f.pos.y = top + r * 0.4f;
f.landed = true;
f.lifeTimer = randF(2.0f, 4.5f);
break;
}
}
}
} else {
f.lifeTimer -= dt;
bool ok = false;
for (const auto& col : m_colliders) {
if (col.isCircle) {
float dx = f.pos.x - col.center.x, tr = col.radius + r * 0.3f;
if (std::abs(dx) <= col.radius * 0.85f && f.pos.y >= col.center.y) {
float ey = col.center.y + std::sqrt(std::max(0.0f, tr * tr - dx * dx));
if (std::abs(f.pos.y - ey) < 5.0f) {
float dir = (dx >= 0.0f) ? 1.0f : -1.0f;
f.pos.x += dir * (6.0f + (std::abs(dx) / std::max(1.0f, col.radius)) * 18.0f) * dt;
float ndx = f.pos.x - col.center.x;
if (std::abs(ndx) <= col.radius * 0.85f) {
f.pos.y = col.center.y + std::sqrt(std::max(0.0f, tr * tr - ndx * ndx));
ok = true;
}
break;
}
}
} else {
float top = col.box.getMaxY() - 2.0f;
if (f.pos.x >= col.box.getMinX() + 3.0f && f.pos.x <= col.box.getMaxX() - 3.0f && std::abs(f.pos.y - (top + r * 0.4f)) < 4.5f) {
f.pos.x += f.vel.x * 0.25f * dt;
ok = true;
break;
}
}
}
if (!ok) f.landed = false;
else if (f.lifeTimer <= 0.0f) { spawnFlake(f, false); continue; }
}
if (f.pos.y < -10.0f) { spawnFlake(f, false); continue; }
if (f.pos.x < 0.0f) f.pos.x += win.width;
if (f.pos.x > win.width) f.pos.x -= win.width;
bool blocked = false;
for (const auto& z : m_blockedZones) if (z.containsPoint(f.pos)) { blocked = true; break; }
if (blocked) { f.sprite->setVisible(false); continue; }
f.sprite->setVisible(true);
float alpha = f.opacity * ((f.landed && f.lifeTimer < 1.0f) ? std::max(0.0f, f.lifeTimer) : 1.0f);
f.sprite->setPosition(f.pos);
f.sprite->setOpacity(static_cast(alpha * 255.0f));
f.sprite->setScale((r * 2.0f) / 32.0f);
}
}
public:
static SnowLayer* create() {
auto ret = new SnowLayer();
if (ret && ret->init()) { ret->autorelease(); return ret; }
CC_SAFE_DELETE(ret);
return nullptr;
}
};
class SnowSceneWatcher : public CCObject {
public:
void checkScene(float) {
auto scene = CCDirector::sharedDirector()->getRunningScene();
if (scene && !scene->getChildByID("vibecode-snow-layer"_spr)) {
auto snow = SnowLayer::create();
snow->setID("vibecode-snow-layer"_spr);
scene->addChild(snow, 1);
}
}
};
$on_mod(Loaded) {
static auto watcher = new SnowSceneWatcher();
CCDirector::sharedDirector()->getScheduler()->scheduleSelector(schedule_selector(SnowSceneWatcher::checkScene), watcher, 0.1f, false);
}
