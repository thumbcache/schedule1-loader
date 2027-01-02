#include "robbery_core.hpp"

namespace robbery {
const std::vector<Shop> shops = {
    {"handy_hanks", "Handy Hank's", {"Hank", ""}, {106.50f, 1.17f, 23.47f}, {105.8f, 0.6f, 28.4f}, {104.8f, 0.1f, 25.5f}, {104.95f, -0.4f, 22.1f}, {108.6f, 3.4f, 29.2f}, 320, 700, Shop::Goods, true},
    {"dans_hardware", "Dan's Hardware", {"Dan", ""}, {-15.93f, -2.67f, 137.66f}, {-18.5f, -3.2f, 138.8f}, {-19.8f, -3.7f, 137.5f}, {-19.7f, -4.2f, 136.2f}, {-14.3f, -0.8f, 139.4f}, 280, 620, Shop::Goods, true},
    {"gas_mart_central", "Gas-Mart (Central)", {"Meg", "Javier"}, {16.67f, 1.47f, -2.29f}, {}, {}, {}, {}, 180, 420, Shop::None, false},
    {"gas_mart_west", "Gas-Mart (West)", {"Chloe", "Charles"}, {-116.95f, -2.58f, 63.53f}, {}, {}, {}, {}, 160, 380, Shop::None, false},
    {"boutique", "Boutique", {"Herbert", ""}, {72.87f, 1.44f, -12.42f}, {70.8f, 1.2f, -14.6f}, {70.8f, 0.4f, -10.4f}, {66.9f, 0.0f, -15.5f}, {74.8f, 3.8f, -10.5f}, 500, 1100, Shop::Goods, true},
    {"pawn_shop", "Pawn Shop", {"Mick", ""}, {-62.42f, 1.11f, 48.82f}, {-63.1f, 0.4f, 46.9f}, {-61.2f, 0.1f, 52.0f}, {-66.9f, -0.4f, 44.9f}, {-57.6f, 3.4f, 51.9f}, 450, 950, Shop::Safe, true},
    {"barbershop", "Barbershop", {"Anna", ""}, {-28.47f, 1.27f, 33.90f}, {}, {-24.7f, 0.1f, 33.5f}, {-30.9f, -0.4f, 29.2f}, {-24.85f, 3.4f, 35.2f}, 120, 300, Shop::None, true},
    {"clothing", "Thrifty Threads", {"Fiona", ""}, {-25.75f, 1.14f, 8.38f}, {}, {-23.7f, 0.1f, 12.4f}, {-28.5f, -0.4f, 6.2f}, {-23.85f, 3.8f, 18.6f}, 220, 500, Shop::None, true},
    {"tattoo", "Tattoo Parlour", {"Dean", ""}, {-132.22f, -2.96f, 72.08f}, {}, {-131.5f, -3.9f, 67.4f}, {-138.0f, -4.4f, 66.0f}, {-131.6f, -0.6f, 72.8f}, 200, 460, Shop::None, true},
    {"dealership", "Hyland Autos", {"Jeremy", ""}, {24.96f, 1.22f, -42.05f}, {25.5f, 0.9f, -43.2f}, {12.6f, 0.1f, -44.5f}, {10.9f, -0.4f, -44.3f}, {34.5f, 4.6f, -32.7f}, 600, 1300, Shop::Keys, true, 30},
};
const Spot pharmacy{-53.5f, -3.9f, 122.8f}, cabinet{-47.55f, -2.75f, 119.6f};
}
