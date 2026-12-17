#include <Geode/Geode.hpp>
#include <vector>
#include <random>
#include <cmath>
#include <algorithm>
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
    std::vector<Snowflake> m_flakes;
    std::vector<ButtonCollider> m_colliders;
    std::mt19937 m_rng;
    float m_scanTimer = 0.0f;
    float m_tiltX = 0.0f;

    bool init() override {
        if (!CCLayer::init()) return false;
        this->setTouchEnabled(false);
        this->setKeypadEnabled(false);
        this->setAccelerometerEnabled(true);
        m_rng.seed(std::random_device{}());
        syncFlakeCount(static_cast<int>(Mod::get()->getSettingValue<int64_t>("flake-count")), true);
        this->scheduleUpdate();
        return true;
    }

    void didAccelerate(CCAcceleration* pAccelerationValue) override {
        if (!pAccelerationValue) return;
        float rawTilt = static_cast<float>(pAccelerationValue->x);
        m_tiltX = m_tiltX * 0.85f + std::clamp(rawTilt, -1.0f, 1.0f) * 0.15f;
    }

    float randF(float a, float b) { return std::uniform_real_distribution<float>(a, b)(m_rng); }

    void spawnFlake(Snowflake& f, bool randomY = false) {
        auto win = CCDirector::sharedDirector()->getWinSize();
        f.pos = CCPoint(randF(0.0f, win.width), randomY ? randF(0.0f, win.height) : win.height + randF(5.0f, 40.0f));
        f.baseRadius = randF(2.0f, 3.8f);
        f.vel = CCPoint(randF(-8.0f, 8.0f), -randF(35.0f, 80.0f));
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

    bool isSquareButton(CCMenuItem* btn, bool isMainMenu) {
        if (btn->getParent() && btn->getParent()->getParent() && typeinfo_cast<LevelCell*>(btn->getParent()->getParent())) {
            return true;
        }
        if (!isMainMenu) {
            CCSize s = btn->getContentSize();
            float w = s.width * std::abs(btn->getScaleX());
            if (w > 65.0f) return true;
        }
        return false;
    }

    bool containsTextLabel(CCNode* node) {
        if (!node) return false;
        if (typeinfo_cast<CCLabelBMFont*>(node) || typeinfo_cast<CCLabelTTF*>(node)) return true;
        if (auto ch = node->getChildren()) {
            for (unsigned int i = 0; i < ch->count(); ++i) {
                if (containsTextLabel(static_cast<CCNode*>(ch->objectAtIndex(i)))) return true;
            }
        }
        return false;
    }

    CCRect getWorldRect(CCNode* node) {
        CCSize s = node->getContentSize();
        CCPoint bl = node->convertToWorldSpace(CCPointZero);
        CCPoint tr = node->convertToWorldSpace(CCPoint(s.width, s.height));
        float minX = std::min(bl.x, tr.x), maxX = std::max(bl.x, tr.x);
        float minY = std::min(bl.y, tr.y), maxY = std::max(bl.y, tr.y);
        return CCRect(minX, minY, maxX - minX, maxY - minY);
    }
    void scanScene(CCNode* node, bool& inGame, bool& isPaused, bool isMainMenu, CCRect clipRect, bool hasClip) {
        if (!node || !node->isVisible() || node == this) return;
        bool isGameNode = (typeinfo_cast<PlayLayer*>(node) || typeinfo_cast<LevelEditorLayer*>(node));
        if (isGameNode) inGame = true;
        if (typeinfo_cast<PauseLayer*>(node) || typeinfo_cast<EditorPauseLayer*>(node)) isPaused = true;

        if (auto list = typeinfo_cast<GJListLayer*>(node)) {
            CCRect r = getWorldRect(list);
            clipRect = CCRect(r.getMinX() + 8.0f, r.getMinY() + 12.0f, r.size.width - 16.0f, r.size.height - 32.0f);
            hasClip = true;
        }

        if (!isGameNode) {
            if (auto btn = typeinfo_cast<CCMenuItem*>(node)) {
                if (btn->isEnabled() && !typeinfo_cast<CCMenuItemLabel*>(btn) && !containsTextLabel(btn)) {
                    CCRect r = getWorldRect(btn);
                    float w = r.size.width, h = r.size.height;
                    if (w > 12.0f && h > 12.0f && w < 250.0f && h < 250.0f) {
                        CCPoint mid = CCPoint(r.getMidX(), r.getMidY());
                        if (!hasClip || clipRect.containsPoint(mid)) {
                            float ratio = w / h;
                            bool square = isSquareButton(btn, isMainMenu);
                            if (isMainMenu && ratio >= 0.85f && ratio <= 1.15f && w > 105.0f) {
                                m_colliders.push_back(ButtonCollider{CCRect(r.getMinX() + w * 0.34f, r.getMinY(), w * 0.32f, h * 0.96f), false, CCPointZero, 0.0f});
                                m_colliders.push_back(ButtonCollider{CCRect(r.getMinX() + w * 0.14f, r.getMinY(), w * 0.72f, h * 0.83f), false, CCPointZero, 0.0f});
                            } else if (isMainMenu && ratio >= 0.85f && ratio <= 1.15f && w > 75.0f) {
                                m_colliders.push_back(ButtonCollider{CCRect(r.getMinX() + w * 0.35f, r.getMinY(), w * 0.30f, h * 0.86f), false, CCPointZero, 0.0f});
                                m_colliders.push_back(ButtonCollider{CCRect(r.getMinX() + w * 0.18f, r.getMinY(), w * 0.64f, h * 0.73f), false, CCPointZero, 0.0f});
                            } else {
                                CCRect finalBox = square ? CCRect(r.getMinX() + 3.0f, r.getMinY() + 3.0f, w - 6.0f, h - 6.0f) : r;
                                ButtonCollider col{finalBox};
                                if (!square && ratio >= 0.85f && ratio <= 1.15f) {
                                    col.isCircle = true;
                                    col.center = mid;
                                    col.radius = std::min(w, h) * 0.45f;
                                }
                                m_colliders.push_back(col);
                            }
                        }
                    }
                }
            } else if (auto lbl = typeinfo_cast<CCLabelBMFont*>(node)) {
                CCRect r = getWorldRect(lbl);
                if (r.size.height >= 13.0f && r.size.height < 65.0f) {
                    float heightFactor = (r.size.height >= 22.0f) ? 0.90f : 0.72f;
                    if (auto chars = lbl->getChildren()) {
                        for (unsigned int i = 0; i < chars->count(); ++i) {
                            auto chSpr = typeinfo_cast<CCSprite*>(chars->objectAtIndex(i));
                            if (!chSpr || !chSpr->isVisible()) continue;
                            CCRect cr = getWorldRect(chSpr);
                            if (cr.size.width > 3.0f && cr.size.height > 7.0f) {
                                CCPoint mid = CCPoint(cr.getMidX(), cr.getMidY());
                                if (!hasClip || clipRect.containsPoint(mid)) {
                                    CCRect charBox(cr.getMinX() + 0.5f, cr.getMinY(), cr.size.width - 1.0f, cr.size.height * heightFactor);
                                    m_colliders.push_back(ButtonCollider{charBox, false, CCPointZero, 0.0f});
                                }
                            }
                        }
                    }
                }
            } else if (isMainMenu) {
                if (auto spr = typeinfo_cast<CCSprite*>(node)) {
                    auto win = CCDirector::sharedDirector()->getWinSize();
                    CCRect r = getWorldRect(spr);
                    if (r.size.width > win.width * 0.45f && r.size.width < win.width * 0.85f &&
                        r.size.height > 25.0f && r.size.height < 85.0f &&
                        r.getMidY() > win.height * 0.70f && std::abs(r.getMidX() - win.width * 0.5f) < 40.0f) {
                        static const float letters[12][2] = {
                            {0.006f, 0.058f}, {0.072f, 0.052f}, {0.132f, 0.060f}, {0.200f, 0.070f},
                            {0.278f, 0.052f}, {0.338f, 0.058f}, {0.404f, 0.060f}, {0.472f, 0.060f},
                            {0.695f, 0.064f}, {0.768f, 0.064f}, {0.842f, 0.062f}, {0.912f, 0.066f}
                        };
                        for (const auto& l : letters) {
                            m_colliders.push_back(ButtonCollider{CCRect(r.getMinX() + r.size.width * l[0], r.getMinY(), r.size.width * l[1], r.size.height * 0.88f), false, CCPointZero, 0.0f});
                        }
                    }
                }
            }
        }

        if (auto ch = node->getChildren()) {
            for (unsigned int i = 0; i < ch->count(); ++i) {
                auto c = static_cast<CCNode*>(ch->objectAtIndex(i));
                if (isGameNode && !typeinfo_cast<PauseLayer*>(c) && !typeinfo_cast<EditorPauseLayer*>(c)) continue;
                scanScene(c, inGame, isPaused, isMainMenu, clipRect, hasClip);
            }
        }
    }
    void update(float dt) override {
        if (dt > 0.1f) dt = 0.1f;
        auto scene = this->getParent();
        if (!scene || !Mod::get()->getSettingValue<bool>("enabled")) {
            for (auto& f : m_flakes) if (f.sprite) f.sprite->setVisible(false);
            return;
        }

        m_scanTimer -= dt;
        static bool lastInGame = false, lastPaused = false;
        if (m_scanTimer <= 0.0f) {
            m_scanTimer = 0.06f;
            lastInGame = false;
            lastPaused = false;
            m_colliders.clear();
            bool isMainMenu = (scene->getChildByType<MenuLayer>(0) != nullptr);
            scanScene(scene, lastInGame, lastPaused, isMainMenu, CCRectZero, false);
        }

        if (lastInGame && !lastPaused) {
            for (auto& f : m_flakes) if (f.sprite) f.sprite->setVisible(false);
            return;
        }

        auto mod = Mod::get();
        syncFlakeCount(static_cast<int>(mod->getSettingValue<int64_t>("flake-count")), false);
        float speed = static_cast<float>(mod->getSettingValue<double>("fall-speed"));
        float sizeM = static_cast<float>(mod->getSettingValue<double>("flake-size"));
        auto win = CCDirector::sharedDirector()->getWinSize();
        float gravityWindX = m_tiltX * 140.0f;

        for (auto& f : m_flakes) {
            if (!f.sprite) continue;
            float r = f.baseRadius * sizeM;

            if (!f.landed) {
                f.phase += dt * 2.5f * speed;
                float prevY = f.pos.y;
                f.pos.x += (f.vel.x + gravityWindX + std::sin(f.phase) * 16.0f) * dt * speed;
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
                        float top = col.box.getMaxY();
                        if (f.pos.x >= col.box.getMinX() && f.pos.x <= col.box.getMaxX() && (prevY + 3.0f) >= top && f.pos.y <= top) {
                            f.pos.y = top + r * 0.45f;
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
                                float slopeSpeed = (6.0f + (std::abs(dx) / std::max(1.0f, col.radius)) * 18.0f);
                                f.pos.x += (dir * slopeSpeed + gravityWindX * 0.4f) * dt;
                                float ndx = f.pos.x - col.center.x;
                                if (std::abs(ndx) <= col.radius * 0.85f) {
                                    f.pos.y = col.center.y + std::sqrt(std::max(0.0f, tr * tr - ndx * ndx));
                                    ok = true;
                                }
                                break;
                            }
                        }
                    } else {
                        float top = col.box.getMaxY();
                        if (f.pos.x >= col.box.getMinX() && f.pos.x <= col.box.getMaxX() && std::abs(f.pos.y - (top + r * 0.45f)) < 4.5f) {
                            f.pos.x += (f.vel.x * 0.25f + gravityWindX * 0.45f) * dt;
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

            f.sprite->setVisible(true);
            float alpha = f.opacity * ((f.landed && f.lifeTimer < 1.0f) ? std::max(0.0f, f.lifeTimer) : 1.0f);
            f.sprite->setPosition(f.pos);
            f.sprite->setOpacity(static_cast<GLubyte>(alpha * 255.0f));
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
            scene->addChild(snow, 1000);
        }
    }
};

$on_mod(Loaded) {
    static auto watcher = new SnowSceneWatcher();
    CCDirector::sharedDirector()->getScheduler()->scheduleSelector(schedule_selector(SnowSceneWatcher::checkScene), watcher, 0.1f, false);
}
