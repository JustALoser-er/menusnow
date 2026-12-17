#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <vector>
#include <random>
#include <cmath>
#include <algorithm>

using namespace geode::prelude;

struct Snowflake {
    CCPoint pos;
    CCPoint vel;
    float baseRadius;
    float phase;
    float opacity;
    bool landed = false;
    float lifeTimer = 0.0f;
};

class SnowOverlayLayer : public CCLayer {
protected:
    CCDrawNode* m_drawer = nullptr;
    std::vector<Snowflake> m_flakes;
    std::vector<CCRect> m_buttonBoxes;
    std::mt19937 m_rng;

    bool init() override {
        if (!CCLayer::init()) return false;

        this->setTouchEnabled(false);

        m_rng.seed(std::random_device{}());
        m_drawer = CCDrawNode::create();
        this->addChild(m_drawer);

        int initialCount = static_cast<int>(Mod::get()->getSettingValue<int64_t>("flake-count"));
        syncFlakeCount(initialCount, true);

        this->scheduleUpdate();
        return true;
    }

    float randFloat(float min, float max) {
        std::uniform_real_distribution<float> dist(min, max);
        return dist(m_rng);
    }

    void spawnFlake(Snowflake& f, bool randomY = false) {
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        f.pos.x = randFloat(0.0f, winSize.width);
        f.pos.y = randomY ? randFloat(0.0f, winSize.height) : winSize.height + randFloat(5.0f, 40.0f);
        f.baseRadius = randFloat(2.0f, 3.8f);
        f.vel.y = -randFloat(35.0f, 85.0f);
        f.vel.x = randFloat(-10.0f, 10.0f);
        f.phase = randFloat(0.0f, 6.28f);
        f.opacity = randFloat(0.6f, 0.95f);
        f.landed = false;
        f.lifeTimer = 0.0f;
    }

    void syncFlakeCount(int targetCount, bool randomY = false) {
        if (targetCount < 0) targetCount = 0;
        size_t target = static_cast<size_t>(targetCount);

        if (m_flakes.size() < target) {
            size_t toAdd = target - m_flakes.size();
            for (size_t i = 0; i < toAdd; ++i) {
                Snowflake flake;
                spawnFlake(flake, randomY);
                m_flakes.push_back(flake);
            }
        } else if (m_flakes.size() > target) {
            m_flakes.resize(target);
        }
    }

    void collectButtons(CCNode* node) {
        if (!node || !node->isVisible() || node == this) return;

        if (typeinfo_cast<PlayLayer*>(node) || typeinfo_cast<LevelEditorLayer*>(node)) {
            return;
        }

        if (auto btn = typeinfo_cast<CCMenuItem*>(node)) {
            if (btn->isEnabled() && btn->getContentSize().width > 5.0f && btn->getContentSize().height > 5.0f) {
                CCPoint worldPos = btn->convertToWorldSpace(CCPointZero);
                CCSize size = btn->getContentSize();
                float scaleX = std::abs(btn->getScaleX());
                float scaleY = std::abs(btn->getScaleY());

                CCRect box(
                    worldPos.x + 2.0f,
                    worldPos.y,
                    (size.width * scaleX) - 4.0f,
                    size.height * scaleY
                );
                m_buttonBoxes.push_back(box);
            }
        }

        auto children = node->getChildren();
        if (children) {
            for (unsigned int i = 0; i < children->count(); ++i) {
                collectButtons(static_cast<CCNode*>(children->objectAtIndex(i)));
            }
        }
    }

    bool shouldShowSnow(CCScene* scene) {
        if (!scene) return false;
        if (!Mod::get()->getSettingValue<bool>("enabled")) return false;

        bool inGameplayOrEditor = false;
        bool isPaused = false;

        auto children = scene->getChildren();
        if (children) {
            for (unsigned int i = 0; i < children->count(); ++i) {
                auto child = static_cast<CCNode*>(children->objectAtIndex(i));
                if (typeinfo_cast<PlayLayer*>(child) || typeinfo_cast<LevelEditorLayer*>(child)) {
                    inGameplayOrEditor = true;
                }
                if (typeinfo_cast<PauseLayer*>(child)) {
                    isPaused = true;
                }
            }
        }

        if (inGameplayOrEditor) {
            return isPaused;
        }
        return true;
    }

    void update(float dt) override {
        if (dt > 0.1f) dt = 0.1f;

        auto scene = CCDirector::sharedDirector()->getRunningScene();
        if (!shouldShowSnow(scene)) {
            m_drawer->setVisible(false);
            return;
        }

        m_drawer->setVisible(true);
        m_drawer->clear();

        auto mod = Mod::get();
        int targetCount = static_cast<int>(mod->getSettingValue<int64_t>("flake-count"));
        float speedMult = static_cast<float>(mod->getSettingValue<double>("fall-speed"));
        float sizeMult = static_cast<float>(mod->getSettingValue<double>("flake-size"));

        syncFlakeCount(targetCount, false);

        m_buttonBoxes.clear();
        collectButtons(scene);

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        for (auto& f : m_flakes) {
            float radius = f.baseRadius * sizeMult;

            if (!f.landed) {
                f.phase += dt * 2.5f * speedMult;
                float prevY = f.pos.y;
                f.pos.x += (f.vel.x + std::sin(f.phase) * 18.0f) * dt * speedMult;
                f.pos.y += f.vel.y * dt * speedMult;

                for (const auto& box : m_buttonBoxes) {
                    float topEdge = box.getMaxY();
                    if (f.pos.x >= box.getMinX() && f.pos.x <= box.getMaxX()) {
                        if (prevY >= topEdge && f.pos.y <= topEdge) {
                            f.pos.y = topEdge + radius * 0.5f;
                            f.landed = true;
                            f.lifeTimer = randFloat(2.5f, 5.0f);
                            break;
                        }
                    }
                }
            } else {
                f.lifeTimer -= dt;
                f.pos.x += f.vel.x * 0.25f * dt;

                bool stillSupported = false;
                for (const auto& box : m_buttonBoxes) {
                    if (f.pos.x >= box.getMinX() && f.pos.x <= box.getMaxX() &&
                        std::abs(f.pos.y - (box.getMaxY() + radius * 0.5f)) < 4.5f) {
                        stillSupported = true;
                        break;
                    }
                }

                if (!stillSupported) {
                    f.landed = false;
                } else if (f.lifeTimer <= 0.0f) {
                    spawnFlake(f, false);
                    continue;
                }
            }

            if (f.pos.y < -10.0f) {
                spawnFlake(f, false);
                continue;
            }
            if (f.pos.x < 0.0f) f.pos.x += winSize.width;
            if (f.pos.x > winSize.width) f.pos.x -= winSize.width;

            float alpha = f.opacity;
            if (f.landed && f.lifeTimer < 1.0f) {
                alpha *= std::max(0.0f, f.lifeTimer);
            }

            ccColor4F color = {1.0f, 1.0f, 1.0f, alpha};
            m_drawer->drawDot(f.pos, radius, color);
        }
    }

public:
    static SnowOverlayLayer* create() {
        auto ret = new SnowOverlayLayer();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

class $modify(SnowMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto overlay = OverlayManager::get();
        if (overlay && !overlay->getChildByID("vibecode-snow-layer"_spr)) {
            auto snow = SnowOverlayLayer::create();
            snow->setID("vibecode-snow-layer"_spr);
            overlay->addChild(snow, 99999);
        }

        return true;
    }
};
