void journal(const Play& p) {
    const Color veil{0.025f, 0.018f, 0.045f, 0.88f};
    const Color paper{0.085f, 0.055f, 0.105f, 0.98f};
    const Color inset{0.115f, 0.075f, 0.135f, 1.0f};
    const Color selected{0.205f, 0.135f, 0.205f, 1.0f};
    const Color gold{0.72f, 0.53f, 0.29f, 1.0f};
    const Color muted{0.65f, 0.57f, 0.49f, 1.0f};

    auto text = [&](int id, float x, float y, float w = 256.0f, float h = 36.0f) {
        float scale = id==35 ? .83f : .96f;
        blit(words,x+w*.5f-256*scale,y+h*.5f-36*scale,512*scale,72*scale,0,id*72,512,72);
    };
    auto digits = [&](int value, int places, float x, float y) {
        for (int i = places - 1; i >= 0; --i) {
            const int digit = value % 10;
            value /= 10;
            blit(ui, x + static_cast<float>(i) * 32.0f, y, 32.0f, 42.0f,
                 static_cast<float>(digit * 48), 384.0f, 48.0f, 64.0f);
        }
    };
    auto time = [&](int ticks, float x, float y) {
        const int centiseconds = ticks / 60 * 100 + ticks % 60 * 100 / 60;
        const int seconds = centiseconds / 100;
        digits(seconds / 60, 2, x, y);
        blit(ui, x + 64.0f, y, 32.0f, 42.0f, 480.0f, 384.0f, 48.0f, 64.0f);
        digits(seconds % 60, 2, x + 96.0f, y);
        blit(ui, x + 160.0f, y, 32.0f, 42.0f, 480.0f, 384.0f, 48.0f, 64.0f);
        digits(centiseconds % 100, 2, x + 192.0f, y);
    };
    auto button = [&](int id, float x, float w) {
        box(x, 804.0f, w, 88.0f, inset);
        box(x, 804.0f, w, 1.0f, gold);
        box(x, 891.0f, w, 1.0f, gold);
        box(x, 804.0f, 1.0f, 88.0f, gold);
        box(x + w - 1.0f, 804.0f, 1.0f, 88.0f, gold);
        text(id, x + (w - 256.0f) * 0.5f, 830.0f);
    };

    box(0.0f, 0.0f, 1920.0f, 1080.0f, veil);
    box(420.0f, 168.0f, 1080.0f, 756.0f, paper);
    box(420.0f, 168.0f, 1080.0f, 1.0f, gold);
    box(420.0f, 923.0f, 1080.0f, 1.0f, gold);
    box(420.0f, 168.0f, 1.0f, 756.0f, gold);
    box(1499.0f, 168.0f, 1.0f, 756.0f, gold);
    box(432.0f, 180.0f, 1056.0f, 1.0f, gold);
    box(432.0f, 911.0f, 1056.0f, 1.0f, gold);
    box(432.0f, 180.0f, 1.0f, 732.0f, gold);
    box(1487.0f, 180.0f, 1.0f, 732.0f, gold);
    box(480.0f, 196.0f, 960.0f, 1.0f, gold);
    box(480.0f, 316.0f, 960.0f, 1.0f, gold);

    const int tabs[3]{16, 17, 18};
    for (int i = 0; i < 3; ++i) {
        const float x = 480.0f + static_cast<float>(i) * 320.0f;
        if (p.page.tab == i) {
            box(x, 220.0f, 320.0f, 90.0f, selected);
            box(x + 24.0f, 308.0f, 272.0f, 2.0f, gold);
        }
        text(tabs[i], x + 32.0f, 247.0f);
    }

    if (p.page.tab == 0) {
        const int n = p.pouch.rows();
        const int first = p.page.start(n);
        const int visible = n - first < 4 ? n - first : 4;
        if (visible == 0) {
            box(480.0f, 332.0f, 960.0f, 90.0f, inset);
            text(19, 832.0f, 359.0f);
        }
        for (int i = 0; i < visible; ++i) {
            const float y = 332.0f + static_cast<float>(i) * 94.0f;
            const int id = p.pouch.idAt(first + i);
            box(480.0f, y, 960.0f, 90.0f, p.page.row == first + i ? selected : inset);
            box(480.0f, y + 89.0f, 960.0f, 1.0f, muted);
            if ((id >> 16) == 13) {
                const auto* f = item.frame(id & 65535, 0);
                if (f != nullptr) {
                    blit(item.t, 496.0f, y + 17.0f, 56.0f, 56.0f,
                         static_cast<float>(f->x), static_cast<float>(f->y),
                         static_cast<float>(f->w), static_cast<float>(f->h));
                }
            }
            text(34, 568.0f, y + 27.0f, 128.0f, 36.0f);
            if((id>>16)==13)digits(id & 65535, 2, 708.0f, y + 24.0f);
            else digits(id, 6, 686.0f, y + 24.0f);
            text(22, 880.0f, y + 27.0f, 128.0f, 36.0f);
            digits(p.pouch.count(id), 2, 1008.0f, y + 24.0f);
            const int life = p.pouch.life(id);
            const int mana = p.pouch.mana(id);
            if (life > 0 || mana > 0) {
                text(life>0?23:84, 1120.0f, y + 27.0f, 192.0f, 36.0f);
                digits(std::min(999,life>0?life:mana), 3, 1312.0f, y + 24.0f);
            } else {
                text(24, 1120.0f, y + 27.0f, 192.0f, 36.0f);
            }
        }
        box(480.0f, 724.0f, 960.0f, 1.0f, gold);
        text(20, 480.0f, 744.0f, 128.0f, 36.0f);
        digits(p.hp, 3, 608.0f, 741.0f);
        text(21, 768.0f, 744.0f, 128.0f, 36.0f);
        digits(p.mp, 3, 896.0f, 741.0f);
        text(p.notice == 28 || p.notice == 29 ? p.notice : (p.writable?35:40), 1088.0f, 744.0f);
        if (n > 4) {
            button(30, 480.0f, 220.0f);
            button(31, 720.0f, 220.0f);
        }
        if (n > 0) {
            button(25, 980.0f, 220.0f);
        }
    } else if (p.page.tab == 1) {
        box(480.0f, 332.0f, 960.0f, 90.0f, inset);
        text(p.hard ? 33 : 32, 832.0f, 359.0f);
        text(1, 608.0f, 451.0f);
        time(p.ticks, 1008.0f, 448.0f);
        box(480.0f, 512.0f, 960.0f, 1.0f, gold);
        text(3, 608.0f, 547.0f);
        digits(p.score, 3, 1008.0f, 544.0f);
        box(480.0f, 608.0f, 960.0f, 1.0f, gold);
        text(4, 608.0f, 643.0f);
        digits(p.props.opened, 2, 1008.0f, 640.0f);
    } else if (p.page.tab == 2) {
        box(480.0f, 332.0f, 960.0f, 90.0f, inset);
        text(p.hard ? 33 : 32, 832.0f, 359.0f);
        box(480.0f, 512.0f, 960.0f, 1.0f, gold);
        if (p.personalBest == 0) {
            text(27, 832.0f, 547.0f);
        } else {
            text(2, 608.0f, 547.0f);
            time(p.personalBest, 1008.0f, 544.0f);
        }
    }
    button(26, 1220.0f, 220.0f);
}
