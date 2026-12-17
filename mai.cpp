#include <Geode/Geode.hpp>
#include <vector>
#include <random>
#include <cmath>
#include <algorithm>

using namespace geode::prelude;

struct Snowflake {
    CCSprite* sprite = nullptr;
    CCPoint pos;
    CCPoint vel;
    float baseRadius;
    float phase;
    float opacity;
    bool landed = false;
    float lifeTimer = 0.0f;
};

// Генерируем гарантированно рабочую текстуру круглой снежинки в памяти
static CCTexture2D* getSnowTexture() {
    static CCTexture2D* tex = nullptr;
    if (tex) return tex;

    const int size = 32;
    std::vector<uint8_t> data(size * size * 4, 0);
    float center = (size - 1) * 0.5f;
    float maxDist = size * 0.5f;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float dx = x - center;
            float dy = y - center;
            float dist = std::sqrt(dx * dx + dy * dy) / maxDist;
            float alpha = std::clamp(1.0f - std::pow(dist, 2.2f), 0.0f, 1.0f);

            int idx = (y * size + x) * 4;
            data[idx + 0] = 255;
            data[idx + 1] = 255;
            data[idx + 2] = 255;
            data[idx + 3] = static_cast<uint8_t>(alpha * 255.0f);
        }
    }

    tex = new CCTexture2D();
    tex->initWithData(data.data(), kCCTexture2DPixelFormat_RGBA8888, size, size, CCSize(size, size));
    return tex;
}

class SnowLayer : public CCLayer {
protected:
    std::vector<Snowflake> m_flakes;
    std::vector<CCRect> m_buttonBoxes;
    std::mt19937 m_rng;

    bool init() override {
        if (!CCLayer::init()) return false;

        this->setTouchEnabled(false);
        this->setKeypadEnabled(false);
        m_rng.seed(std::random_device{}());

        int initialCount = static_cast<int>(Mod::get()->getSettingValue<int64_t>("flake-count"));
        syncFlakeCount(initialCount, true);

        this->scheduleUpdate();
        return true;
    }

    float randFloat(float min, float max) {
        std::uniform_real_distribution<float> dist(min, max);
        return dist(m_rng);
    }

    CCSprite* createFlakeSprite() {
        auto spr = CCSprite::createWithTexture(getSnowTexture());
        this->addChild(spr);
        return spr;
    }

    void spawnFlake(Snowflake& f, bool randomY = false) {
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        f.pos.x = randFloat(0.0f, winSize.width);
        f.pos.y = randomY ? randFloat(0.0f, winSize.height) : winSize.height + randFloat(5.0f, 40.0f);
        f.baseRadius = randFloat(2.2f, 4.2f);
        f.vel.y = -randFloat(35.0f, 85.0f);
        f.vel.x = randFloat(-10.0f, 10.0f);
        f.phase = randFloat(0.0f, 6.28f);
        f.opacity = randFloat(0.65f, 0.95f);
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
                flake.sprite = createFlakeSprite();
                spawnFlake(flake, randomY);
                m_flakes.push_back(flake);
            }
        } else if (m_flakes.size() > target) {
            for (size_t i = target; i < m_flakes.size(); ++i) {
                if (m_flakes[i].sprite) {
                    m_flakes[i].sprite->removeFromParent();
                }
            }
            m_flakes.resize(target);
        }
    }

    void scanScene(CCNode* node, bool& inGameplayOrEditor, bool& isPaused) {
        if (!node || !node->isVisible() || node == this) return;

        bool isGameNode = (typeinfo_cast<PlayLayer*>(node) != nullptr || typeinfo_cast<LevelEditorLayer*>(node) != nullptr);
        if (isGameNode) {
            inGameplayOrEditor = true;
        }
        if (typeinfo_cast<PauseLayer*>(node) || typeinfo_cast<EditorPauseLayer*>(node)) {
            isPaused = true;
        }

        if (!isGameNode) {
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
        }

        auto children = node->getChildren();
        if (children) {
            for (unsigned int i = 0; i < children->count(); ++i) {
                auto child = static_cast<CCNode*>(children->objectAtIndex(i));
                if (isGameNode && !typeinfo_cast<PauseLayer*>(child) && !typeinfo_cast<EditorPauseLayer*>(child)) {
                    continue;
                }
                scanScene(child, inGameplayOrEditor, isPaused);
            }
        }
    }

    void setAllFlakesVisible(bool visible) {
        for (auto& f : m_flakes) {
            if (f.sprite) f.sprite->setVisible(visible);
        }
    }

    void update(float dt) override {
        if (dt > 0.1f) dt = 0.1f;

        if (!Mod::get()->getSettingValue<bool>("enabled")) {
            setAllFlakesVisible(false);
            return;
        }

        auto scene = this->getParent();
        if (!scene) {
            setAllFlakesVisible(false);
            return;
        }

        bool inGameplayOrEditor = false;
        bool isPaused = false;
        m_buttonBoxes.clear();
        scanScene(scene, inGameplayOrEditor, isPaused);

        if (inGameplayOrEditor && !isPaused) {
            setAllFlakesVisible(false);
            return;
        }

        auto mod = Mod::get();
        int targetCount = static_cast<int>(mod->getSettingValue<int64_t>("flake-count"));
        float speedMult = static_cast<float>(mod->getSettingValue<double>("fall-speed"));
        float sizeMult = static_cast<float>(mod->getSettingValue<double>("flake-size"));

        syncFlakeCount(targetCount, false);

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        for (auto& f : m_flakes) {
            if (!f.sprite) continue;
            f.sprite->setVisible(true);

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

            f.sprite->setPosition(f.pos);
            f.sprite->setOpacity(static_cast<GLubyte>(alpha * 255.0f));
            f.sprite->setScale((radius * 2.0f) / 32.0f);
        }
    }

public:
    static SnowLayer* create() {
        auto ret = new SnowLayer();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

// Глобальный наблюдатель: проверяет текущую сцену и гарантированно вешает на неё снег
class SnowSceneWatcher : public CCObject {
public:
    void checkScene(float) {
        auto scene = CCDirector::sharedDirector()->getRunningScene();
        if (scene && !scene->getChildByID("vibecode-snow-layer"_spr)) {
            auto snow = SnowLayer::create();
            snow->setID("vibecode-snow-layer"_spr);
            scene->addChild(snow, 10000);
        }
    }
};

$on_mod(Loaded) {
    static auto watcher = new SnowSceneWatcher();
    CCDirector::sharedDirector()->getScheduler()->scheduleSelector(
        schedule_selector(SnowSceneWatcher::checkScene),
        watcher,
        0.1f,
        false
    );
}