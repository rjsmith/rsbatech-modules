// OscController and its fader, encoder and button kinds (src/osc/OscController.hpp, src/OscController.cpp):
// turns incoming TouchOSC values into a 0..1 controller value.
#include "test.hpp"
#include "osc/OscController.hpp"

#include <memory>

using namespace TheModularMind;

namespace {
std::unique_ptr<OscController> create(const std::string& address, float value = -1.f, uint32_t ts = 0,
                                      CONTROLLERMODE mode = CONTROLLERMODE::DIRECT) {
	return std::unique_ptr<OscController>(OscController::Create(address, 3, mode, value, ts));
}
} // namespace

TEST("OscController::Create picks the controller kind from the address suffix") {
	auto f = create("/fader");
	auto e = create("/1/encoder");
	auto b = create("/button");
	CHECK(f && std::string(f->getTypeString()) == "FDR");
	CHECK(e && std::string(e->getTypeString()) == "ENC");
	CHECK(b && std::string(b->getTypeString()) == "BTN");
	CHECK_EQ(f->getControllerId(), 3);
	CHECK_EQ(f->getAddress(), std::string("/fader"));
}

TEST("OscController::Create returns null for an unknown address") {
	CHECK(!create("/knob"));
	CHECK(!create("/fader/info")); // a feedback address, not a control
}

TEST("OscController::Create keeps the mode for faders and buttons; encoders are always DIRECT") {
	CHECK(create("/fader", 0.f, 0, CONTROLLERMODE::PICKUP1)->getControllerMode() == CONTROLLERMODE::PICKUP1);
	CHECK(create("/button", 0.f, 0, CONTROLLERMODE::TOGGLE)->getControllerMode() == CONTROLLERMODE::TOGGLE);
	CHECK(create("/encoder", 0.f, 0, CONTROLLERMODE::TOGGLE)->getControllerMode() == CONTROLLERMODE::DIRECT);
}

TEST("Fader: accepts untimestamped values and newer timestamps, rejects stale ones") {
	auto f = create("/fader", 0.2f, 10);
	CHECK_EQ(f->getCurrentValue(), 0.2f);

	CHECK(f->setCurrentValue(0.3f, 11));
	CHECK_EQ(f->getCurrentValue(), 0.3f);

	CHECK(!f->setCurrentValue(0.9f, 11)); // same timestamp
	CHECK(!f->setCurrentValue(0.9f, 5));  // older
	CHECK_EQ(f->getCurrentValue(), 0.3f);

	CHECK(f->setCurrentValue(0.4f, 0)); // ts 0 always applies
	CHECK_EQ(f->getCurrentValue(), 0.4f);
}

TEST("Encoder: timestamped values are relative steps scaled by sensitivity") {
	auto e = create("/encoder", 0.5f, 0);
	CHECK_EQ(e->getSensitivity(), int(OscController::ENCODER_DEFAULT_SENSITIVITY)); // by value: the constant has no out-of-line definition

	e->setCurrentValue(OscController::ENCODER_DEFAULT_SENSITIVITY / 10.f, 1);
	CHECK_NEAR(e->getCurrentValue(), 0.6f, 1e-6);

	e->setCurrentValue(-OscController::ENCODER_DEFAULT_SENSITIVITY / 5.f, 2);
	CHECK_NEAR(e->getCurrentValue(), 0.4f, 1e-6);
}

TEST("Encoder: steps are clamped to 0..1 and stale timestamps are ignored") {
	auto e = create("/encoder", 0.9f, 0);
	CHECK(e->setCurrentValue(10000.f, 1));
	CHECK_EQ(e->getCurrentValue(), 1.f);

	e->setCurrentValue(-100000.f, 2);
	CHECK_EQ(e->getCurrentValue(), 0.f);

	e->setCurrentValue(649.f, 2); // not newer
	CHECK_EQ(e->getCurrentValue(), 0.f);
}

TEST("Encoder: setSensitivity() changes the step size") {
	auto e = create("/encoder", 0.f, 0);
	e->setSensitivity(100);
	e->setCurrentValue(10.f, 1);
	CHECK_NEAR(e->getCurrentValue(), 0.1f, 1e-6);
}

TEST("Encoder: ts 0 sets an absolute value, and reports whether it is valid") {
	auto e = create("/encoder", 0.f, 0);
	CHECK(e->setCurrentValue(0.7f, 0));
	CHECK_EQ(e->getCurrentValue(), 0.7f);
	CHECK(!e->setCurrentValue(-1.f, 0)); // -1 means "no value"
}

TEST("Button: timestamped values are clamped to 0..1") {
	auto b = create("/button", 0.f, 0);
	CHECK(b->setCurrentValue(5.f, 1));
	CHECK_EQ(b->getCurrentValue(), 1.f);
	CHECK(b->setCurrentValue(-5.f, 2));
	CHECK_EQ(b->getCurrentValue(), 0.f);
	b->setCurrentValue(1.f, 2); // not newer
	CHECK_EQ(b->getCurrentValue(), 0.f);
}

TEST("OscController: reset() clears id, timestamp and values") {
	auto f = create("/fader", 0.5f, 7);
	f->setValueIn(0.5f);
	f->setValueIndicate(0.5f);
	f->reset();
	CHECK_EQ(f->getControllerId(), -1);
	CHECK_EQ(f->getTs(), (uint32_t)0);
	CHECK_EQ(f->getCurrentValue(), -1.f);
	CHECK_EQ(f->getValueIn(), -1.f);
	CHECK_EQ(f->getValueIndicate(), -1.f);
}
