// Constants of the transcendental functions (i8087.cpp), 128 bit significands: { sign, exponent, high, low }

static const W W_LN2   = { false, -1, 0xb17217f7d1cf79abULL, 0xc9e3b39803f2f6afULL };
static const W W_LOG2E = { false, 0, 0xb8aa3b295c17f0bbULL, 0xbe87fed0691d3e89ULL };
static const W W_PI    = { false, 1, 0xc90fdaa22168c234ULL, 0xc4c6628b80dc1cd1ULL };
static const W W_PI_2  = { false, 0, 0xc90fdaa22168c234ULL, 0xc4c6628b80dc1cd1ULL };
static const W W_2_PI  = { false, -1, 0xa2f9836e4e441529ULL, 0xfc2757d1f534ddc1ULL };

// 2^(k/16) - 1, k = -16..16
static const W EXP2_TAB[] = {
  { true, -1, 0x8000000000000000ULL, 0x0000000000000000ULL },
  { true, -2, 0xf4aa7930676f09d6ULL, 0x746d48e7bd567c9cULL },
  { true, -2, 0xe8d47c382ae85232ULL, 0x08373af14eb586e0ULL },
  { true, -2, 0xdc785918a9dc7993ULL, 0xe0524e3ea34a6c50ULL },
  { true, -2, 0xcf901f5ce48ead21ULL, 0x72a5b9cfa37a1213ULL },
  { true, -2, 0xc2159b3edcbddca4ULL, 0xbeddc1ec288c045dULL },
  { true, -2, 0xb40252ac9d5d8e2bULL, 0xc685013bd1df1fcaULL },
  { true, -2, 0xa54f822b7abd6a73ULL, 0x6cfeae6e14cba277ULL },
  { true, -2, 0x95f619980c4336f7ULL, 0x4d04ec99156a82c2ULL },
  { true, -2, 0x85eeb8c14fe79282ULL, 0xaefdc09325e0a10cULL },
  { true, -3, 0xea6357baabe4948bULL, 0x0754bcda6c898322ULL },
  { true, -3, 0xc76dcfab81edfc70ULL, 0x7729f1c1a834e44aULL },
  { true, -3, 0xa2ec0cd4a58a542fULL, 0x1965d119bf4b0088ULL },
  { true, -4, 0xf999089eab58f777ULL, 0xcd3b57db916661afULL },
  { true, -4, 0xa9f9c8c116de3689ULL, 0x7e9452647c8d582aULL },
  { true, -5, 0xada82eadb7933d38ULL, 0x462f3851267f03c9ULL },
  { false, 0, 0, 0 },
  { false, -5, 0xb5586cf9890f6298ULL, 0xb92b71842a983643ULL },
  { false, -4, 0xb95c1e3ea8bd6e6fULL, 0xbe4628758a53c902ULL },
  { false, -3, 0x8e1e9b9d588e19b0ULL, 0x7eb6c70572d64ec1ULL },
  { false, -3, 0xc1bf828c6dc54b7aULL, 0x356918c17217b7b3ULL },
  { false, -3, 0xf7a993048d088d6dULL, 0x0488f84f5dcfee8bULL },
  { false, -2, 0x97fb5aa6c544e3a8ULL, 0x72f5fd885c41c06cULL },
  { false, -2, 0xb560fba90a852b19ULL, 0x2602a323d668bb12ULL },
  { false, -2, 0xd413cccfe7799211ULL, 0x65f626cdd52afa7cULL },
  { false, -2, 0xf4228e7d6030dafaULL, 0xa2047ed9b43ebde8ULL },
  { false, -1, 0x8ace5422aa0db5baULL, 0x7c55a192c9bb3e6fULL },
  { false, -1, 0x9c49182a3f0901c7ULL, 0xc46b071f2be58ddbULL },
  { false, -1, 0xae89f995ad3ad5e8ULL, 0x734d1773205a7fbcULL },
  { false, -1, 0xc199bdd85529c222ULL, 0x0cb12a091ba66794ULL },
  { false, -1, 0xd5818dcfba48725dULL, 0xa05aeb66e0dca9f6ULL },
  { false, -1, 0xea4afa2a490d9858ULL, 0xf73a18f5db301f87ULL },
  { false, 0, 0x8000000000000000ULL, 0x0000000000000000ULL },
};

// 1/n!, n = 1..13: expm1(x) = x (c0 + x (c1 + ...))
static const W EXPM1_C[] = {
  { false, 0, 0x8000000000000000ULL, 0x0000000000000000ULL },
  { false, -1, 0x8000000000000000ULL, 0x0000000000000000ULL },
  { false, -3, 0xaaaaaaaaaaaaaaaaULL, 0xaaaaaaaaaaaaaaabULL },
  { false, -5, 0xaaaaaaaaaaaaaaaaULL, 0xaaaaaaaaaaaaaaabULL },
  { false, -7, 0x8888888888888888ULL, 0x8888888888888889ULL },
  { false, -10, 0xb60b60b60b60b60bULL, 0x60b60b60b60b60b6ULL },
  { false, -13, 0xd00d00d00d00d00dULL, 0x00d00d00d00d00d0ULL },
  { false, -16, 0xd00d00d00d00d00dULL, 0x00d00d00d00d00d0ULL },
  { false, -19, 0xb8ef1d2ab6399c7dULL, 0x560e4472800b8ef2ULL },
  { false, -22, 0x93f27dbbc4fae397ULL, 0x780b69f5333c725bULL },
  { false, -26, 0xd7322b3faa271c7fULL, 0x3a3f25c1bee38f10ULL },
  { false, -29, 0x8f76c77fc6c4bdaaULL, 0x26d4c3d67f425f60ULL },
  { false, -33, 0xb092309d43684be5ULL, 0x1c198e91d7b4269eULL },
};

// reciprocal * 128 of the 32 intervals of [1, 2). 1 and 1/2 at the ends: log2 of numbers near 1 keeps its precision
static const uint8_t LOG_RC[32] = { 128, 122, 119, 115, 112, 109, 106, 104, 101, 99, 96, 94, 92, 90, 88, 86, 84, 83, 81, 80, 78, 77, 75, 74, 72, 71, 70, 69, 68, 67, 66, 64 };

// -log2(LOG_RC[i] / 128)
static const W LOG2_RC[] = {
  { false, 0, 0, 0 },
  { false, -4, 0x8dd9953002a4e866ULL, 0x31514aef39ce6303ULL },
  { false, -4, 0xd769c8d5b33a7280ULL, 0x471bcfd53e17e7a8ULL },
  { false, -3, 0x9e37db2866f2850bULL, 0x22563c9ed9462091ULL },
  { false, -3, 0xc544c055fde99333ULL, 0x54dbf16fb0695ee3ULL },
  { false, -3, 0xed61169f220e97f2ULL, 0x2ba704dcaa76f41dULL },
  { false, -2, 0x8b4e029b1f8ac391ULL, 0xa87c02eaf36e2c29ULL },
  { false, -2, 0x995ff71b8773432dULL, 0x124bc6f1acf95dc4ULL },
  { false, -2, 0xaefee78f75707221ULL, 0x6b6c874dd96e1d75ULL },
  { false, -2, 0xbdc4f8167955698fULL, 0x89e2eb553b279b3dULL },
  { false, -2, 0xd47fcb8c0852f0c0ULL, 0xbfe9dbebf2e8a45eULL },
  { false, -2, 0xe40cee16a2ff21c4ULL, 0xaec562332791fe38ULL },
  { false, -2, 0xf3efaff29c559a77ULL, 0xda8ad649da21eab0ULL },
  { false, -1, 0x8215ea5cd3e4c4c7ULL, 0x9b39ffeebc29372aULL },
  { false, -1, 0x8a62b07f3457c407ULL, 0x050799beaaab2941ULL },
  { false, -1, 0x92e050231df57d6fULL, 0xae441c09d761c549ULL },
  { false, -1, 0x9b9115db83a3dd2dULL, 0x352bea51e58ea9e8ULL },
  { false, -1, 0x9ffd6a73a78eaf35ULL, 0x4527d82c8214ddcaULL },
  { false, -1, 0xa8ff971810a5e181ULL, 0x7fd3b7d7e5d148bbULL },
  { false, -1, 0xad961ed0cb91d406ULL, 0xdb502402c94092cdULL },
  { false, -1, 0xb6efe153c7e319f6ULL, 0xe91ad16ecff10111ULL },
  { false, -1, 0xbbb3e094b3d228d3ULL, 0xda3e961a96c580faULL },
  { false, -1, 0xc56c23679b4d206eULL, 0x169535fb8bf577c8ULL },
  { false, -1, 0xca6143a49626d820ULL, 0x3dc2687fcf939696ULL },
  { false, -1, 0xd47fcb8c0852f0c0ULL, 0xbfe9dbebf2e8a45eULL },
  { false, -1, 0xd9aa2c3b0ea3cbc1ULL, 0x5c1a7f14b168b365ULL },
  { false, -1, 0xdee74ee64b0c38d3ULL, 0xb087205eb55aea85ULL },
  { false, -1, 0xe437bdbf5254459cULL, 0x4d3a591ae6854787ULL },
  { false, -1, 0xe99c090536ece983ULL, 0x33ac7d9ebba8a53cULL },
  { false, -1, 0xef14c7605d60654cULL, 0x308b454666de8f99ULL },
  { false, -1, 0xf4a2964538813c67ULL, 0x64fc87b4a41f7b70ULL },
  { false, 0, 0x8000000000000000ULL, 0x0000000000000000ULL },
};

// 1/(2n + 1): atanh(x) = x (c0 + x^2 (c1 + ...)), atan(x) the same with alternate signs
static const W ATANH_C[] = {
  { false, 0, 0x8000000000000000ULL, 0x0000000000000000ULL },
  { false, -2, 0xaaaaaaaaaaaaaaaaULL, 0xaaaaaaaaaaaaaaabULL },
  { false, -3, 0xccccccccccccccccULL, 0xcccccccccccccccdULL },
  { false, -3, 0x9249249249249249ULL, 0x2492492492492492ULL },
  { false, -4, 0xe38e38e38e38e38eULL, 0x38e38e38e38e38e4ULL },
  { false, -4, 0xba2e8ba2e8ba2e8bULL, 0xa2e8ba2e8ba2e8baULL },
  { false, -4, 0x9d89d89d89d89d89ULL, 0xd89d89d89d89d89eULL },
  { false, -4, 0x8888888888888888ULL, 0x8888888888888889ULL },
  { false, -5, 0xf0f0f0f0f0f0f0f0ULL, 0xf0f0f0f0f0f0f0f1ULL },
};

// atan(i/16)
static const W ATAN_TAB[] = {
  { false, 0, 0, 0 },
  { false, -5, 0xffaaddb967ef4e36ULL, 0xcb2792dc0e2e0d51ULL },
  { false, -4, 0xfeadd4d5617b6e32ULL, 0xc897989f3e888ef8ULL },
  { false, -3, 0xbdcbda5e72d81134ULL, 0x7b0b4f881c9c7488ULL },
  { false, -3, 0xfadbafc96406eb15ULL, 0x6dc79ef5f7a217e6ULL },
  { false, -2, 0x9b13b9b83f5e5e69ULL, 0xc5abb498d27af328ULL },
  { false, -2, 0xb7b0ca0f26f78473ULL, 0x8aa32122dcfe4483ULL },
  { false, -2, 0xd327761e611fe5b6ULL, 0x427c95e9001e7136ULL },
  { false, -2, 0xed63382b0dda7b45ULL, 0x6fe445ecbc3a8d03ULL },
  { false, -1, 0x832bf4a6d9867e2aULL, 0x4b6a09cb61a515c1ULL },
  { false, -1, 0x8f005d5ef7f59f9bULL, 0x5c835e1665c43748ULL },
  { false, -1, 0x9a2f80e671bdda20ULL, 0x4226f8e2204ff3bdULL },
  { false, -1, 0xa4bc7d1934f70924ULL, 0x19a87f2a457dac9fULL },
  { false, -1, 0xaeac4c38b4d8c080ULL, 0x14725e2f3e52070aULL },
  { false, -1, 0xb8053e2bc2319e73ULL, 0xcb2da55210a4443dULL },
  { false, -1, 0xc0ce85b8ac526640ULL, 0x89dd62c46e92fa25ULL },
  { false, -1, 0xc90fdaa22168c234ULL, 0xc4c6628b80dc1cd1ULL },
};

// sin(x) = x (c0 + x^2 (c1 + ...))
static const W SIN_C[] = {
  { false, 0, 0x8000000000000000ULL, 0x0000000000000000ULL },
  { true, -3, 0xaaaaaaaaaaaaaaaaULL, 0xaaaaaaaaaaaaaaabULL },
  { false, -7, 0x8888888888888888ULL, 0x8888888888888889ULL },
  { true, -13, 0xd00d00d00d00d00dULL, 0x00d00d00d00d00d0ULL },
  { false, -19, 0xb8ef1d2ab6399c7dULL, 0x560e4472800b8ef2ULL },
  { true, -26, 0xd7322b3faa271c7fULL, 0x3a3f25c1bee38f10ULL },
  { false, -33, 0xb092309d43684be5ULL, 0x1c198e91d7b4269eULL },
  { true, -41, 0xd73f9f399dc0f88eULL, 0xc32b58774657f48fULL },
  { false, -49, 0xca963b81856a5359ULL, 0x3028cbbb8d7ff53cULL },
  { true, -57, 0x97a4da340a0ab926ULL, 0x50f61dbdcb3a5abfULL },
  { false, -66, 0xb8dc77b6e7ab8c5fULL, 0x78a37e77372290c2ULL },
  { true, -75, 0xbb0da098b1c0cecbULL, 0xdc3826ebfb13cc27ULL },
  { false, -84, 0x9f9e66e8b2fd46a7ULL, 0x22520cbbb7885c4aULL },
};

// cos(x) = c0 + x^2 (c1 + ...)
static const W COS_C[] = {
  { false, 0, 0x8000000000000000ULL, 0x0000000000000000ULL },
  { true, -1, 0x8000000000000000ULL, 0x0000000000000000ULL },
  { false, -5, 0xaaaaaaaaaaaaaaaaULL, 0xaaaaaaaaaaaaaaabULL },
  { true, -10, 0xb60b60b60b60b60bULL, 0x60b60b60b60b60b6ULL },
  { false, -16, 0xd00d00d00d00d00dULL, 0x00d00d00d00d00d0ULL },
  { true, -22, 0x93f27dbbc4fae397ULL, 0x780b69f5333c725bULL },
  { false, -29, 0x8f76c77fc6c4bdaaULL, 0x26d4c3d67f425f60ULL },
  { true, -37, 0xc9cba54603e4e905ULL, 0xd6f8a2efd1f27546ULL },
  { false, -45, 0xd73f9f399dc0f88eULL, 0xc32b58774657f48fULL },
  { true, -53, 0xb413c31dcbecbbddULL, 0x8024435161554bc3ULL },
  { false, -62, 0xf2a15d201011283dULL, 0x4e5695fc785d5dffULL },
  { true, -70, 0x8671cb6dbfc294a2ULL, 0x86485bf99c763abcULL },
  { false, -80, 0xf96780cb97abbe65ULL, 0x25a033e54ec51034ULL },
};

