#include <SDL3/SDL.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <future>
#include <memory>
#include <random>
#include <stdexcept>

#include "assistant/Chat.hpp"
#include "assistant/GameLog.hpp"
#include "assistant/LiveParameters.hpp"
#include "backend/Simulation.hpp"
#include "frontend/AiProcess.hpp"
#include "frontend/Camera.hpp"
#include "frontend/ChatPanel.hpp"
#include "frontend/Gl.hpp"
#include "frontend/Graph.hpp"
#include "frontend/GraphicsCard.hpp"
#include "frontend/Hud.hpp"
#include "frontend/Input.hpp"
#include "frontend/Renderer.hpp"
#include "frontend/Window.hpp"

namespace {

std::string hudText(const Parameters& parameters, int fps, Simulation& simulation) {
    const HudParameters& p = parameters.hud;
    std::string text = "Island " + std::to_string(parameters.terrain.seed) + "\n";
    if (p.show_fps) text += "FPS " + std::to_string(fps) + "\n";
    for (const auto& t : simulation.takeTimings()) {
        char line[80];
        SDL_snprintf(line, sizeof line, "%s %d: %.2f ms\n", t.name.c_str(), int(t.count), double(t.milliseconds));
        if (p.show_timings) text += line;
    }
    int built = 0, ruins = 0;
    for (const House& house : simulation.world().houses) built += house.isBuilt(), ruins += house.isRuin();
    text += "Houses " + std::to_string(built) + ", ruins " + std::to_string(ruins) + "\n";
    for (const auto& [kind, name] : {std::pair{Kind::Gorilla, "Gorillas"}, {Kind::Goat, "Goats"}, {Kind::Rabbit, "Rabbits"}})
        if (const int killed = simulation.fights().killed(kind)) text += std::string(name) + " killed " + std::to_string(killed) + "\n";
    return text;
}

Panel treePanel(const Forest& forest, const Tree& tree) {
    if (!tree.bearsFruit) return {"Plain tree", "Bears no fruit", {}, {}, {}};
    Panel panel{"Fruit tree", "", {}, tree.fruitColor, {}};
    panel.subtitle = "Fruits: " + std::to_string(tree.ripeFruits()) + " / " + std::to_string(tree.fruits.size());
    for (const Fruit& fruit : tree.fruits) {
        panel.slots.push_back(fruit.ripe);
        const int seconds = int(std::ceil(forest.timeLeft(fruit)));
        char time[16];
        SDL_snprintf(time, sizeof time, "%d:%02d", seconds / 60, seconds % 60);
        panel.rows.push_back({fruit.ripe ? "Falls in" : "Grows in", time});
    }
    return panel;
}

Panel textPanel(const Description& text) {
    Panel panel{text.title, text.state, {}, {}, {}};
    for (const auto& [name, value] : text.rows) panel.rows.push_back({name, value});
    return panel;
}

// Generates the world in the background, so that the window can be closed meanwhile.
std::unique_ptr<Simulation> loadWorld(const Parameters& parameters, const Controls& controls, const Window& window,
                                      const Painter& painter, Hud& hud) {
    auto loading = std::async(std::launch::async, [&] { return std::make_unique<Simulation>(parameters); });
    hud.setText("Loading...");
    while (loading.wait_for(std::chrono::milliseconds(15)) != std::future_status::ready) {
        // Generation cannot be interrupted and there is nothing to save: end the process now.
        if (readEvents(controls).quit) std::_Exit(EXIT_SUCCESS);
        int width = 0, height = 0;
        SDL_GetWindowSizeInPixels(window.handle, &width, &height);
        gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        painter.begin(width, height);
        hud.draw(painter, width, height, SDL_GetWindowPixelDensity(window.handle));
        painter.end();
        SDL_GL_SwapWindow(window.handle);
    }
    hud.setText("");
    return loading.get();
}

void run(int argc, char** argv) {
    std::string parametersPath, screenshotPath, seed;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--parameters") && i + 1 < argc) parametersPath = argv[++i];
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) screenshotPath = argv[++i];
        else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = argv[++i];
        else throw std::runtime_error("usage: sdl_idle_game [--seed NUMBER_OR_WORD] [--parameters FILE] [--screenshot FILE.bmp]");
    }

    if (parametersPath.empty()) parametersPath = findFile("IA/parameters.json");
    LiveParameters liveParameters(parametersPath);
    const Parameters parameters = [&] {
        Parameters p = loadParameters(parametersPath);
        if (!seed.empty()) p.terrain.seed = seedOf(seed);
        if (p.terrain.seed == 0) p.terrain.seed = 1 + int(std::random_device{}() % 999999u);  // short enough to be noted
        return p;
    }();
    const std::string& quality = parameters.graphics.quality;
    if (quality != "auto" && quality != "high" && quality != "simple") throw std::runtime_error("graphics.quality must be auto, high or simple, not " + quality);
    if (quality != "simple") preferDedicatedCard();
    const Sdl sdl;
    const Controls controls(parameters.controls);
    const Window window(parameters.window);
    const auto name = [](GLenum what) { return std::string(reinterpret_cast<const char*>(gl::GetString(what))); };
    const bool dedicated = isDedicatedCard(name(GL_VENDOR), name(GL_RENDERER)), high = quality == "auto" ? dedicated : quality == "high";
    SDL_Log("OpenGL %s on %s: %s graphics card, %s quality", name(GL_VERSION).c_str(), name(GL_RENDERER).c_str(),
            dedicated ? "dedicated" : "no dedicated", high ? "high" : "simple");

    const Painter painter(findFile(parameters.hud.font));
    Hud hud(parameters.hud);
    Graph graph(parameters.graph, parameters.hud);
    const std::unique_ptr<Simulation> simulation = loadWorld(parameters, controls, window, painter, hud);
    const World& world = simulation->world();
    Camera camera(parameters.camera, world);
    Renderer renderer(parameters, world, high);

    // At most one of them is selected.
    int selectedTree = -1, selectedHouse = -1;
    Simulation::Selection selected;
    bool locked = false;    // the camera follows the selected creature and looks at it...
    Vec3 selectedPosition;   // ...which was here at the last frame
    const auto select = [&](int tree, int house, Simulation::Selection creature) {
        selectedTree = tree;
        selectedHouse = house;
        selected = creature;
        locked = bool(creature);
        if (creature) selectedPosition = creature.species->positionOf(creature.id).value_or(Vec3{});
    };
    struct Next {  // one button per species
        const Species* species;
        int last = -1;  // selected
    };
    Next nexts[] = {{&simulation->gorillas()}, {&simulation->humans()}, {&simulation->goats()}, {&simulation->rabbits()}};
    hud.setButtons({"Next gorilla", "Next human", "Next goat", "Next rabbit"});

    // The AI only knows the files next to the parameters. A game that takes a picture does not write them.
    const std::filesystem::path folder = std::filesystem::absolute(parametersPath).parent_path();
    Chat chat(folder);
    ChatPanel chatPanel(parameters.assistant, parameters.hud);
    std::optional<GameLog> log;
    if (screenshotPath.empty()) log.emplace(folder, parameters.terrain.seed, parameters.assistant.log_seconds, parameters.assistant.log_hours, parameters.assistant.old_logs);

    std::optional<AiProcess> ai;
    if (log && parameters.assistant.run_ai) ai.emplace(folder);

    const Uint64 start = SDL_GetTicksNS();
    Uint64 previous = start;
    for (bool running = true; running;) {
        const Requests requests = readEvents(controls, chatPanel.isTyping());
        if (requests.quit) running = false;

        const Uint64 now = SDL_GetTicksNS();
        const float frameSeconds = float(now - previous) * 1e-9f;
        const float dt = std::min(frameSeconds, 0.1f);  // no leap after a freeze
        const bool measured = hud.countFrame(frameSeconds);
        if (measured) hud.setText(hudText(parameters, hud.fps(), *simulation));
        previous = now;

        // The mouse, in coordinates of the 3D view: -1 to 1, y up.
        int windowWidth = 1, windowHeight = 1;
        SDL_GetWindowSize(window.handle, &windowWidth, &windowHeight);
        const float density = SDL_GetWindowPixelDensity(window.handle);
        const float viewHeight = float(windowHeight) - graph.height(float(windowHeight));  // the graph is below
        const float viewAspect = float(windowWidth) / viewHeight;
        const auto viewX = [&](float x) { return 2 * x / float(windowWidth) - 1; };
        const auto viewY = [&](float y) { return 1 - 2 * y / viewHeight; };
        const bool overChat = chatPanel.covers(requests.zoomX * density, requests.zoomY * density);
        if (requests.zoom != 0 && overChat) chatPanel.scroll(requests.zoom);
        else if (requests.zoom != 0 && requests.zoomY < viewHeight) {
            if (locked) camera.zoomTo(selectedPosition, requests.zoom);
            else camera.zoom(requests.zoom, viewX(requests.zoomX), viewY(requests.zoomY), viewAspect, world);
        }
        const bool onGraph = requests.clickY >= viewHeight;
        if (requests.click && onGraph) graph.click(requests.clickX * density, requests.clickY * density);
        const int button = requests.click ? hud.buttonAt(requests.clickX * density, requests.clickY * density) : -1;
        const bool onChat = requests.click && chatPanel.covers(requests.clickX * density, requests.clickY * density);
        if (requests.click) chatPanel.click(requests.clickX * density, requests.clickY * density);
        if (const std::string message = chatPanel.write(requests); !message.empty()) {
            if (!chat.send("player", message)) SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "cannot write the chat in %s", folder.string().c_str());
            if (log) log->note(*simulation, "player", message);
        }
        if (chatPanel.isTyping() != SDL_TextInputActive(window.handle)) {
            if (chatPanel.isTyping()) SDL_StartTextInput(window.handle);
            else SDL_StopTextInput(window.handle);
        }
        const double seconds = double(now - start) * 1e-9;
        chat.update(seconds);
        if (const auto update = liveParameters.update(seconds); update && log) {
            if (update->parameters) simulation->apply(*update->parameters);
            chat.send("game", update->text);
            log->note(*simulation, update->parameters ? "settings" : "settings_error", update->text);
        }
        const bool clicked = requests.click && !onGraph && !onChat && button < 0 && !hud.panelCovers(requests.clickX * density, requests.clickY * density);
        if (clicked) {
            const Vec3 direction = camera.ray(viewX(requests.clickX), viewY(requests.clickY), viewAspect);
            float distance = world.rayToGround(camera.position(), direction, parameters.camera.far_plane);
            const auto creature = simulation->pick(camera.position(), direction, distance);
            const int house = world.pickHouse(camera.position(), direction, distance);
            const int tree = world.pickTree(camera.position(), direction, creature || house >= 0 ? distance : parameters.camera.far_plane);
            if (tree >= 0) select(tree, -1, {});  // it is in front of the others
            else if (house >= 0) select(-1, house, {});
            else select(-1, -1, creature);
        }
        const CameraInput input = chatPanel.isTyping() ? CameraInput{} : controls.read();
        if (input.forward != 0) locked = false;  // the other keys keep the view on the creature
        camera.update(input, dt, world, locked);
        bool jumped = false;
        if (requests.nextCreature)
            if (const auto next = simulation->nextCreature()) {
                camera.lookAt(next->position, world);
                jumped = true;
                select(-1, -1, next->creature);
            }
        if (button >= 0)
            if (const auto creature = Simulation::next(*nexts[button].species, nexts[button].last)) {
                select(-1, -1, creature);
                camera.lookAt(selectedPosition, world);
                jumped = true;
            }
        for (Next& next : nexts)
            if (selected.species == next.species) next.last = selected.id;
        simulation->update(dt, camera.position(), camera.velocity());
        if (log)
            for (const std::string& news : log->update(*simulation)) chat.send("game", news);

        if (selected) {
            if (const auto position = selected.species->positionOf(selected.id)) {
                if (locked) camera.follow(*position - selectedPosition, *position, world);
                selectedPosition = *position;
            } else {
                select(-1, -1, {});  // it does not exist any more
            }
        }
        if (selectedTree >= 0 && !world.forest.trees()[size_t(selectedTree)].standing) selectedTree = -1;
        if (clicked || jumped || measured) {
            std::optional<Panel> panel;
            if (selectedTree >= 0) {
                panel = treePanel(world.forest, world.forest.trees()[size_t(selectedTree)]);
                panel->slotColor = renderer.fruitColor(panel->slotColor);
            }
            else if (selectedHouse >= 0) {
                if (const auto house = simulation->humans().describeHouse(selectedHouse)) panel = textPanel(*house);
            } else if (selected)
                if (const auto creature = selected.species->describe(selected.id)) panel = textPanel(*creature);
            hud.setPanel(panel);
            renderer.highlight(selectedTree, selectedHouse, selected);
        }

        int width = 0, height = 0;
        SDL_GetWindowSizeInPixels(window.handle, &width, &height);
        // Hidden: life goes on, but there is nothing to draw. A window that has the keyboard is
        // visible, whatever the desktop says.
        const SDL_WindowFlags flags = SDL_GetWindowFlags(window.handle);
        const bool hidden = (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED | SDL_WINDOW_HIDDEN)) && !(flags & SDL_WINDOW_INPUT_FOCUS);
        if ((hidden && screenshotPath.empty()) || width <= 0 || height <= 0) {
            SDL_Delay(15);
            continue;
        }
        const int sceneHeight = std::max(1, int(viewHeight * float(height) / float(windowHeight)));
        renderer.draw(*simulation, camera, height - sceneHeight, width, sceneHeight, float(now - start) * 1e-9f);
        float mouseX = 0, mouseY = 0;
        const bool inside = SDL_GetMouseFocus() == window.handle;
        SDL_GetMouseState(&mouseX, &mouseY);
        painter.begin(width, height);
        hud.draw(painter, std::max(1, width - int(chatPanel.width())), sceneHeight, density);
        chatPanel.draw(painter, chat, width, sceneHeight, height, density, seconds);
        graph.draw(painter, simulation->census(), width, height, density, inside ? mouseX * density : -1, inside ? mouseY * density : -1);
        painter.end();
        if (!screenshotPath.empty() && measured) {
            saveScreenshot(screenshotPath, width, height);
            if (const GLenum error = gl::GetError()) throw std::runtime_error("OpenGL error " + std::to_string(error));
            running = false;
        }
        SDL_GL_SwapWindow(window.handle);
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        run(argc, argv);
        return 0;
    } catch (const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
        return 1;
    }
}
