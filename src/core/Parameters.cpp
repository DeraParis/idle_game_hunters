#include "core/Parameters.hpp"

#include <fstream>
#include <stdexcept>

#define JSON_DIAGNOSTICS 1  // error messages name the offending JSON path
#include <nlohmann/json.hpp>

static void from_json(const nlohmann::json& j, Vec3& v) {
    if (!j.is_array() || j.size() != 3) throw std::runtime_error("expected [x, y, z], got " + j.dump());
    v = {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}

// Defines from_json() for a struct: every listed field is read from the key of the same name.
#define READ(Type, ...)                                                             \
    static void from_json(const nlohmann::json& nlohmann_json_j, Type& nlohmann_json_t) { \
        NLOHMANN_JSON_EXPAND(NLOHMANN_JSON_PASTE(NLOHMANN_JSON_FROM, __VA_ARGS__))  \
    }
READ(WindowParameters, title, width, height, maximized, vsync, msaa_samples)
READ(ControlParameters, forward, backward, left, right, rise, fall, turn_left, turn_right,
     next_creature, quit)
READ(CameraParameters, start_position, start_yaw_degrees, pitch_degrees, field_of_view_degrees,
     near_plane, far_plane, move_speed, vertical_speed, turn_speed_degrees, smoothing,
     collision_radius, jump_distance, zoom_fraction, zoom_min_step, zoom_max_step, zoom_closest, max_altitude, max_distance_from_center)
READ(TerrainParameters, seed, varied_shapes, size, cells_per_side, island_radius, coast_irregularity,
     coast_noise_scale, shore_width, sea_level, sea_depth, plains_height, hill_height, hill_noise_scale)
READ(MountainParameters, count, height, height_variation, radius, spread, ridge_noise_scale,
     ridge_strength)
READ(RiverParameters, count, min_source_height, min_length, min_spacing, spring_flow, rain_flow, roughness,
     max_depth, min_half_width, max_half_width, bank_width, bank_height)
READ(PlainTreeParameters, height_min, height_max, foliage_radius_ratio, trunk_radius_ratio,
     foliage_layers)
READ(FruitTreeParameters, trunk_height_min, trunk_height_max, trunk_radius, crown_radius_min,
     crown_radius_max)
READ(TreeParameters, plain_tree_count, fruit_tree_count, room_per_plain_tree, min_spacing, min_height_above_sea,
     max_height_above_sea, max_slope_degrees, river_clearance, grove_noise_scale, grove_strength,
     first_trees, seed_distance, far_seed_chance, spacing_variation, clearings, clearing_radius_min, clearing_radius_max, fruit_tree_clearing,
     plain_tree, fruit_tree)
READ(FruitParameters, min_per_tree, max_per_tree, life_seconds, regrow_seconds, radius, colors)
READ(SimulationParameters, decisions_per_second, far_distance, far_updates_per_second)
READ(CreatureParameters, updates_per_second, view_angle, view_distance, walk_speed, hurry_speed,
     stroll_speed, turn_speed, scan_speed, max_slope, shortest_path, memory_time,
     walked_radius, danger_radius)
READ(GorillaParameters, initial_males, initial_females, min_children, max_children,
     female_hunger_delay, male_hunger_delay, female_max_fruits, growth_time, hungry_male, hungry_female,
     child_meal_delay, mother_wants_fruit, child_range, attack_distance, give_up_distance, eat_time, pick_time,
     mating_time, body_time)
READ(HumanParameters, initial_males, initial_females, min_children, max_children, few_humans, initial_life,
     life_per_fruit, female_max_fruits, growth_time, hunt_gorillas, hunt_goats, hunt_rabbits,
     alone_chance, fighter_chance, goat_alone_chance, rabbit_alone_chance,
     trees_per_house, trees_per_repair, ruin_delay, tired_after, rest_time, starving, healthy,
     satisfied, turn_back_life, desperate, run_speed, help_distance, avoid_distance,
     meeting_distance, lost_distance, house_distance, wood_distance, family_distance,
     waiting_radius, long_walk, head_angle, head_period, house_clearing, danger_time,
     talk_time, talk_delay, eat_time, cut_time, fight_time, body_time)
READ(GoatParameters, mountain_height, initial_males, initial_females, min_children, max_children, crowded_home, run_speed,
     change_home_after, life_time, growth_time, fight_distance,
     fight_time, fight_rest, fight_death_chance, younger_wins, mating_time, body_time)
READ(RabbitParameters, meadow_size, initial_males, initial_females, min_children, max_children, crowded_home, run_speed,
     change_home_after, life_time, growth_time, fight_distance,
     fight_time, fight_rest, fight_death_chance, younger_wins, mating_time, body_time)
READ(BirdParameters, flock_count, min_per_flock, max_per_flock, wingspan, colors, min_speed, max_speed,
     max_acceleration, flaps_per_second, min_altitude, max_altitude,
     ceiling_mountain_ratio, separation_distance,
     separation_weight, alignment_weight, cohesion_weight, goal_weight, wander_weight,
     flight_seconds_min, flight_seconds_max, rest_seconds_min, takeoff_chance_per_second,
     calm_spread_seconds, camera_is_threat, threat_distance, threat_min_approach_speed,
     threat_reaction_seconds, panic_distance, alarm_spread_seconds)
READ(LightingParameters, sun_direction, sun_color, sun_intensity, ambient_intensity,
     shadow_map_size, sharp_shadow_distance, shadow_strength, fog_density)
READ(SightParameters, seen_color, hidden_color, opacity)
READ(DetailParameters, terrain_distance, tree_distance, creature_distance, house_distance)
READ(GraphicsParameters, quality, terrain_distance, tree_distance, creature_distance, house_distance, fur_distance, grass_distance,
     grass_density, grass_height, wind, stones, exposure, bloom, ambient_occlusion, clouds)
READ(HudParameters, show_fps, show_timings, font, fps_update_seconds, text_size, title_size, margin,
     panel_width, panel_opacity, button_opacity, panel_color, text_color)
READ(AssistantParameters, run_ai, ai_threads, log_seconds, log_hours, old_logs, chat_width, player_color, ai_color)
READ(GraphParameters, height, text_size, sample_seconds, window_minutes, point_distance, shown_at_start, colors)
READ(ColorParameters, sky_top, sky_horizon, sand, grass, dry_grass, rock, snow, snow_height,
     sand_height, sea_shallow, sea_deep, river, trunk, plain_tree_foliage, fruit_tree_foliage,
     foliage_variation)
READ(Parameters, window, controls, camera, terrain, mountains, rivers, trees, fruits, simulation,
     creatures, gorillas, humans, goats, rabbits, birds, lighting,
     sight, detail, graphics, hud, assistant, graph, colors)
#undef READ

constexpr int kMaxSeed = 999999999;

int seedOf(const std::string& text) {
    if (text == "random") return 0;
    if (text.empty()) throw std::runtime_error("the seed is empty");
    if (text.find_first_not_of("0123456789") == std::string::npos) {
        if (text.size() > 9) throw std::runtime_error("the seed must have at most 9 digits");
        return std::stoi(text);
    }
    uint64_t number = 14695981039346656037ull;  // FNV-1a
    for (const char c : text) number = (number ^ uint8_t(c)) * 1099511628211ull;
    return 1 + int(number % uint64_t(kMaxSeed));
}

// Nothing in these sections has a meaning under 0, and a huge number would freeze the game.
static void checkNumbers(const nlohmann::json& j, const std::string& path) {
    if (j.is_structured()) {
        for (const auto& [key, value] : j.items()) checkNumbers(value, path + "." + key);
    } else if (j.is_number() && (j.get<double>() < 0 || j.get<double>() > 1e5)) {
        throw std::runtime_error(path + " must be between 0 and 100000");
    }
}

static void validate(const Parameters& p) {
    const auto require = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(message);
    };
    require(p.window.width > 0 && p.window.height > 0, "window: width and height must be > 0");
    require(p.terrain.cells_per_side >= 16 && p.terrain.cells_per_side <= 4096,
            "terrain.cells_per_side must be between 16 and 4096");
    require(p.terrain.seed >= 0 && p.terrain.seed <= kMaxSeed, "terrain.seed must be between 0 and 999999999, \"random\" or a word");
    require(p.terrain.size > 0 && p.terrain.island_radius > 0, "terrain: size and island_radius must be > 0");
    require(p.terrain.coast_noise_scale > 0 && p.terrain.hill_noise_scale > 0 &&
                p.mountains.ridge_noise_scale > 0 && p.trees.grove_noise_scale > 0,
            "every *_noise_scale must be > 0");
    require(p.terrain.shore_width > 0, "terrain.shore_width must be > 0");
    require(p.lighting.sharp_shadow_distance > 0, "lighting.sharp_shadow_distance must be > 0");
    require(p.detail.terrain_distance > 0 && p.detail.tree_distance > 0 && p.detail.creature_distance >= 0 && p.detail.house_distance >= 0,
            "detail: distances must be > 0");
    require(p.hud.text_size > 0 && p.hud.title_size > 0 && p.hud.fps_update_seconds > 0,
            "hud: text_size, title_size and fps_update_seconds must be > 0");
    require(p.hud.font.find("..") == std::string::npos && !p.hud.font.starts_with('/'), "hud.font must be inside the folder of the game");
    require(p.assistant.ai_threads >= 1 && p.assistant.ai_threads <= 64, "assistant.ai_threads must be between 1 and 64");
    require(p.assistant.log_hours > 0, "assistant.log_hours must be > 0");
    require(p.assistant.old_logs >= 0, "assistant.old_logs must be >= 0");
    require(p.assistant.log_seconds >= 1 && p.assistant.chat_width >= 200 && p.assistant.chat_width <= 1000,
            "assistant: need log_seconds >= 1 and 200 <= chat_width <= 1000");
    require(p.graph.height > 0 && p.graph.text_size > 0 && p.graph.sample_seconds > 0 && p.graph.window_minutes >= 1 && p.graph.point_distance >= 0,
            "graph: height, text_size and sample_seconds must be > 0, window_minutes >= 1 and point_distance >= 0");
    require(p.mountains.radius > 0, "mountains.radius must be > 0");
    require(p.rivers.spring_flow > 0 && p.rivers.rain_flow >= 0 && p.rivers.roughness > 0 && p.rivers.max_depth >= 0.25f,
            "rivers: spring_flow and roughness must be > 0, rain_flow >= 0 and max_depth >= 0.25");
    require(p.rivers.min_half_width > 0 && p.rivers.max_half_width >= p.rivers.min_half_width && p.rivers.bank_width > 0,
            "rivers: need 0 < min_half_width <= max_half_width, and bank_width > 0");
    require(p.trees.room_per_plain_tree >= 0, "trees.room_per_plain_tree must be >= 0");
    require(p.trees.first_trees >= 1 && p.trees.seed_distance > 0 && p.trees.far_seed_chance >= 0 && p.trees.spacing_variation >= 0 && p.trees.clearings >= 0 &&
                p.trees.clearing_radius_min >= 0 && p.trees.clearing_radius_min <= p.trees.clearing_radius_max && p.trees.fruit_tree_clearing >= 0,
            "trees: need first_trees >= 1, seed_distance > 0, clearing_radius_min <= clearing_radius_max, and no negative number");
    require(p.trees.plain_tree.foliage_layers >= 1, "trees.plain_tree.foliage_layers must be >= 1");
    require(p.fruits.min_per_tree >= 0 && p.fruits.min_per_tree <= p.fruits.max_per_tree,
            "fruits: need 0 <= min_per_tree <= max_per_tree");
    require(p.fruits.life_seconds > 0 && p.fruits.regrow_seconds > 0,
            "fruits: life_seconds and regrow_seconds must be > 0");
    require(p.camera.zoom_min_step > 0 && p.camera.zoom_min_step <= p.camera.zoom_max_step,
            "camera: need 0 < zoom_min_step <= zoom_max_step");
    require(!p.fruits.colors.empty(), "fruits.colors must contain at least one color");
    require(p.camera.jump_distance > p.camera.collision_radius, "camera.jump_distance must be > collision_radius");
    require(p.simulation.decisions_per_second > 0 && p.simulation.far_updates_per_second > 0,
            "simulation: decisions_per_second and far_updates_per_second must be > 0");
    require(p.creatures.updates_per_second >= 10, "creatures.updates_per_second must be >= 10");
    require(p.creatures.view_angle > 0 && p.creatures.view_angle <= 360 && p.creatures.view_distance > 0,
            "creatures: view_angle must be between 0 and 360, and view_distance > 0");
    require(p.creatures.view_distance <= 300, "creatures.view_distance must be <= 300");
    require(p.creatures.walk_speed > 0 && p.creatures.hurry_speed > 0 && p.creatures.stroll_speed > 0 && p.creatures.turn_speed > 0 &&
                p.creatures.scan_speed > 0 && p.creatures.walked_radius > 0,
            "creatures: speeds and walked_radius must be > 0");
    // More would fill the island and stop the game.
    for (const int most : {p.gorillas.max_children, p.humans.max_children, p.goats.max_children, p.rabbits.max_children})
        require(most <= 10, "max_children must be <= 10");
    for (const int first : {p.gorillas.initial_males, p.gorillas.initial_females, p.humans.initial_males, p.humans.initial_females, p.goats.initial_males,
                            p.goats.initial_females, p.rabbits.initial_males, p.rabbits.initial_females, p.birds.flock_count, p.birds.max_per_flock})
        require(first <= 200, "initial_males, initial_females, flock_count and max_per_flock must be <= 200");
    require(p.creatures.memory_time > 0, "creatures.memory_time must be > 0");
    require(p.sight.opacity >= 0 && p.sight.opacity <= 1, "sight.opacity must be between 0 and 1");
    require(p.creatures.max_slope > 0 && p.creatures.max_slope < 89, "creatures.max_slope must be between 0 and 89");
    require(p.gorillas.female_max_fruits >= 1 && p.humans.female_max_fruits >= 1, "female_max_fruits must be >= 1");
    require(p.gorillas.min_children >= 0 && p.gorillas.min_children <= p.gorillas.max_children,
            "gorillas: need 0 <= min_children <= max_children");
    require(p.gorillas.growth_time > 0, "gorillas.growth_time must be > 0");
    require(p.humans.min_children >= 0 && p.humans.min_children <= p.humans.max_children,
            "humans: need 0 <= min_children <= max_children");
    for (const float chance : {p.humans.alone_chance, p.humans.fighter_chance, p.humans.goat_alone_chance, p.humans.rabbit_alone_chance})
        require(chance >= 0 && chance <= 1, "humans: alone_chance, fighter_chance, goat_alone_chance and rabbit_alone_chance must be between 0 and 1");
    require(p.humans.few_humans >= 0, "humans: few_humans must be >= 0");
    require(p.humans.growth_time > 0 && p.humans.head_period > 0, "humans: growth_time and head_period must be > 0");
    require(p.humans.trees_per_house >= 1 && p.humans.trees_per_repair >= 1 && p.humans.trees_per_repair <= p.humans.trees_per_house,
            "humans: need 1 <= trees_per_repair <= trees_per_house");
    for (const HerdParameters& herd : {static_cast<const HerdParameters&>(p.goats), static_cast<const HerdParameters&>(p.rabbits)}) {
        require(herd.min_children >= 0 && herd.min_children <= herd.max_children, "goats, rabbits: need 0 <= min_children <= max_children");
        require(herd.growth_time > 0 && herd.life_time > herd.growth_time, "goats, rabbits: need 0 < growth_time < life_time");
        require(herd.younger_wins >= 0 && herd.younger_wins <= 1, "goats, rabbits: younger_wins must be between 0 and 1");
    }
    require(p.rabbits.meadow_size >= 40, "rabbits.meadow_size must be >= 40");
    require(p.birds.min_per_flock >= 1 && p.birds.min_per_flock <= p.birds.max_per_flock,
            "birds: need 1 <= min_per_flock <= max_per_flock");
    require(!p.birds.colors.empty(), "birds.colors must contain at least one color");
    require(p.birds.min_speed > 0 && p.birds.min_speed <= p.birds.max_speed && p.birds.wingspan > 0,
            "birds: need 0 < min_speed <= max_speed and wingspan > 0");
    require(p.birds.ceiling_mountain_ratio > 0, "birds.ceiling_mountain_ratio must be > 0");
    require(p.birds.separation_distance > 0 && p.birds.threat_distance > 0,
            "birds: separation_distance and threat_distance must be > 0");
    require(p.camera.near_plane > 0 && p.camera.far_plane > p.camera.near_plane,
            "camera: need 0 < near_plane < far_plane");
    require(p.camera.field_of_view_degrees > 1 && p.camera.field_of_view_degrees < 170,
            "camera.field_of_view_degrees must be between 1 and 170");
    require(std::abs(p.camera.pitch_degrees) < 89, "camera.pitch_degrees must be between -89 and 89");
    // The corners of the near plane must stay inside the collision sphere (checked for
    // a 21:9 window), otherwise the view could cut through a surface it is touching.
    const float t = std::tan(radians(p.camera.field_of_view_degrees) / 2);
    const float corner = p.camera.near_plane * std::sqrt(1 + t * t * (1 + 2.34f * 2.34f));
    require(p.camera.collision_radius > corner,
            "camera.collision_radius is too small for near_plane: the view would clip into surfaces");
}

Parameters parseParameters(const std::string& text) {
    auto json = nlohmann::json::parse(text);
    if (const nlohmann::json::json_pointer seed("/terrain/seed"); json.contains(seed) && json[seed].is_string()) json[seed] = seedOf(json[seed].get<std::string>());
    for (const char* section : {"fruits", "simulation", "creatures", "gorillas", "humans", "goats", "rabbits", "birds"})
        if (json.contains(section)) checkNumbers(json[section], section);
    const auto p = json.get<Parameters>();
    validate(p);
    return p;
}

Parameters loadParameters(const std::string& path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("cannot open " + path);
    try {
        return parseParameters(std::string(std::istreambuf_iterator<char>(file), {}));
    } catch (const std::exception& e) {
        throw std::runtime_error(path + ": " + e.what());
    }
}
