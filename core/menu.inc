void campaign(const Play& p, int hz, bool option)
{
    const Color veil{0.025f, 0.012f, 0.055f, 0.78f};
    const Color panel{0.075f, 0.035f, 0.115f, 0.96f};
    const Color inset{0.045f, 0.020f, 0.075f, 0.98f};
    const Color normal{0.115f, 0.060f, 0.165f, 0.98f};
    const Color selected{0.235f, 0.125f, 0.285f, 0.98f};
    const Color disabled{0.075f, 0.065f, 0.090f, 0.98f};
    const Color gold{0.69f, 0.51f, 0.28f, 0.96f};
    const Color bright{0.91f, 0.73f, 0.43f, 1.0f};
    const Color muted{0.39f, 0.32f, 0.36f, 0.90f};
    const Color shadow{0.015f, 0.008f, 0.025f, 0.98f};

    auto frame = [&](float x, float y, float w, float h,
                     Color fill, Color edge, float thickness) {
        box(x, y, w, h, edge);
        box(x + thickness, y + thickness, w - 2.0f * thickness,
            h - 2.0f * thickness, fill);
    };

    auto button = [&](float x, float y, float w, float h,
                      bool active, bool unavailable = false) {
        const Color edge = unavailable ? muted : (active ? bright : gold);
        frame(x, y, w, h, shadow, edge, active ? 2.0f : 1.0f);
        box(x + 4.0f, y + 4.0f, w - 8.0f, h - 8.0f,
            unavailable ? disabled : (active ? selected : normal));
        box(x + 8.0f, y + 8.0f, w - 16.0f, 1.0f, edge);
        box(x + 8.0f, y + h - 9.0f, w - 16.0f, 1.0f, edge);
        if (active && !unavailable) {
            box(x + 8.0f, y + 12.0f, 2.0f, h - 24.0f, bright);
            box(x + w - 10.0f, y + 12.0f, 2.0f, h - 24.0f, bright);
        }
    };

    auto label = [&](int id, float x, float y, float w, float h) {
        float k=w<210?.86f:1.f;
        blit(words, x+w/2-256*k, y+h/2-36*k, 512*k, 72*k, 0, id * 72, 512, 72);
    };

    auto number = [&](int value, float x, float y) {
        const int n = value < 0 ? 0 : value % 10000;
        if(n>=1000)blit(ui,x-30,y,30,40,(n/1000)*48,384,48,64);
        blit(ui, x, y, 30.0f, 40.0f, (n / 100 % 10) * 48, 384, 48, 64);
        blit(ui, x + 30.0f, y, 30.0f, 40.0f, ((n / 10) % 10) * 48, 384, 48, 64);
        blit(ui, x + 60.0f, y, 30.0f, 40.0f, (n % 10) * 48, 384, 48, 64);
    };

    box(0.0f, 0.0f, 1920.0f, 1080.0f, veil);
    frame(300.0f, 155.0f, 1320.0f, 830.0f, panel, gold, 2.0f);
    frame(309.0f, 164.0f, 1302.0f, 812.0f, panel, muted, 1.0f);

    for (float x : {318.0f, 1602.0f}) {
        for (float y : {173.0f, 967.0f}) {
            box(x - 4.0f, y - 4.0f, 8.0f, 8.0f, bright);
            box(x - 2.0f, y - 2.0f, 4.0f, 4.0f, inset);
        }
    }

    label(41,330,173,300,72);
    label(56+p.nextStage,675,173,190,72);
    label(67+p.preview.hero,866,173,217,72);
    label(42, 1170.0f, 173.0f, 410.0f, 72.0f);
    box(330.0f, 250.0f, 1260.0f, 1.0f, gold);

    for (int i = 0; i < 6; ++i) {
        const float x = 330.0f + static_cast<float>(i) * 210.0f;
        int id=i+(p.secondPage?6:0);
        button(x,262,200,80,p.nextStage==id,id==11);
        label(id==11?55:56+id,x,262,200,80);
        if(id<11&&(p.clearMask[p.nextHard]&(1<<id)))box(x+15,330,170,4,bright);
        if(id<11&&(networkHistory[p.nextHard]&(1<<id)))box(x+15,337,170,4,{.32,.91,.86,1});
        button(x,364,200,80,p.preview.hero==id);
        label(67+id,x,364,200,80);
    }

    for (int i = 0; i < 4; ++i) {
        const float x = 330.0f + static_cast<float>(i) * 210.0f;
        const bool unavailable = i == 3 && !option;
        const bool active = i < 2 ? p.nextHard == (i == 1)
                                  : hz == (i == 2 ? 60 : 90);
        button(x, 475.0f, 200.0f, 75.0f, active, unavailable);
        label(i < 2 ? 32 + i : 44 + i, x, 475.0f, 200.0f, 75.0f);
    }
    button(1170,475,410,75,false);
    label(p.secondPage?80:79,1170,475,410,75);
    box(397,935,17,5,{.32,.91,.86,1});
    label(81,350,916,558,54);
    label(p.nextStage?82:83,955,916,620,54);
    for (int i = 0; i < 3; ++i)
        button(330.0f + i*420.0f, 592.0f, 400.0f, 90.0f, false);
    for (int i = 0; i < 3; ++i)
        blit(gearText,330.0f + i*420.0f,592.0f,400.0f,90.0f,i*400,0,400,90);

    box(330.0f, 700.0f, 1260.0f, 1.0f, gold);
    label(45, 330.0f, 728.0f, 230.0f, 72.0f);
    label(53, 650.0f, 728.0f, 230.0f, 72.0f);
    number(p.preview.damage(), 890.0f, 744.0f);
    label(54, 1130.0f, 728.0f, 230.0f, 72.0f);
    number(p.preview.cost(), 1370.0f, 744.0f);

    button(425.0f, 805.0f, 490.0f, 104.0f, true);
    button(1005.0f, 805.0f, 490.0f, 104.0f, false);
    label(43, 425.0f, 805.0f, 490.0f, 104.0f);
    label(44, 1005.0f, 805.0f, 490.0f, 104.0f);
}
