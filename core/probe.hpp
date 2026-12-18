template<class Play, class Fingerprint>
void verifyDigest(const Play& initial, Fingerprint fn) {
    const auto baseline=fn(initial);
    auto run = [&](const Play& p, const char* name, auto mutate) {
        Play c = p;
        mutate(c);
        if (fn(c) == fn(p)) {
            throw std::runtime_error(std::string("digest collision: ") + name);
        }
    };
    if (fn(initial) != fn(initial)) {
        throw std::runtime_error("digest not repeatable");
    }
    {
        Play o = initial;
        if (fn(o) != fn(initial)) throw std::runtime_error("source mutated: setup");
    }
    run(initial, "stageIndex", [](Play& p){ p.stageIndex = (p.stageIndex + 1) % 11; });
    run(initial, "gear.cooldown", [](Play& p){ p.gear.cooldown += 1; });
    run(initial, "spells.serial", [](Play& p){ p.spells.serial += 1; });
    if (!initial.field.objects.empty()) {
        run(initial, "objects[0].hp", [](Play& p){ p.field.objects[0].hp += 1; });
        run(initial, "objects[0].x", [](Play& p){ p.field.objects[0].x += 1.0f; });
        run(initial, "objects[0].dir", [](Play& p){ p.field.objects[0].dir = -p.field.objects[0].dir; });
    }
    if (!initial.mobs.empty()) {
        run(initial, "mobs[0].lastHit", [](Play& p){ p.mobs[0].lastHit += 1; });
    }
    if (fn(initial) != fn(initial)) {
        throw std::runtime_error("digest not repeatable after");
    }
    Play final_copy = initial;
    if (fn(final_copy) != baseline) throw std::runtime_error("source mutated: final");
}
