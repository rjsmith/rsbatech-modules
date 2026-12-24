#include "PyladesWidget.hpp"
#include "mapping/MappingWidget.hpp"
#include "components/LedTextField.hpp"
#include "plugin.hpp"

namespace RSBATechModules {
namespace Pylades {

struct OscWidget : widget::OpaqueWidget {
	PyladesModule* module;
	TheModularMind::OscelotTextField* ip;
	TheModularMind::OscelotTextField* txPort;
	TheModularMind::OscelotTextField* rxPort;
	NVGcolor color = nvgRGB(0xDA, 0xa5, 0x20);
	NVGcolor white = nvgRGB(0xfe, 0xff, 0xe0);

	void step() override {
		if (!module) return;

		ip->step();
		if (ip->isFocused)
			module->ip = ip->text;
		else
			ip->text = module->ip;

		txPort->step();
		if (txPort->isFocused)
			module->txPort = txPort->text;
		else
			txPort->text = module->txPort;

		rxPort->step();
		if (rxPort->isFocused)
			module->rxPort = rxPort->text;
		else
			rxPort->text = module->rxPort;
	}

	void setOSCPort(std::string ipT, std::string rPort, std::string tPort) {
		clearChildren();
		math::Vec pos;

		TheModularMind::OscelotTextField* ip = createWidget<TheModularMind::OscelotTextField>(pos);
		ip->box.size = mm2px(Vec(32, 5));
		ip->maxTextLength = 253; // the longest DNS host name
		ip->text = ipT;
		addChild(ip);
		this->ip = ip;

		pos = ip->box.getTopRight();
		pos.x = pos.x + 1;
		TheModularMind::OscelotTextField* txPort = createWidget<TheModularMind::OscelotTextField>(pos);
		txPort->box.size = mm2px(Vec(12.5, 5));
		txPort->text = tPort;
		addChild(txPort);
		this->txPort = txPort;

		pos = txPort->box.getTopRight();
		pos.x = pos.x + 37;
		TheModularMind::OscelotTextField* rxPort = createWidget<TheModularMind::OscelotTextField>(pos);
		rxPort->box.size = mm2px(Vec(12.5, 5));
		rxPort->text = rPort;
		addChild(rxPort);
		this->rxPort = rxPort;
	}
};

struct PyladesWidget : MappingWidget {
	PyladesModule* pylades;
	dsp::BooleanTrigger receiveTrigger;
	dsp::BooleanTrigger sendTrigger;

	PyladesWidget(PyladesModule* module)
		: MappingWidget(module, "Pylades", MappingLayout{PyladesModule::PARAM_PREV, PyladesModule::PARAM_NEXT,
		  PyladesModule::PARAM_APPLY, PyladesModule::LIGHT_APPLY, Vec(10.0f, 75.0f), Vec(280.0f, 260.0f)}),
		  pylades(module) {
		OscWidget* oscConfigWidget = createWidget<OscWidget>(mm2px(Vec(5.0f, 12.0f)));
		oscConfigWidget->box.size = mm2px(Vec(77, 5));
		oscConfigWidget->module = module;
		if (module) {
			oscConfigWidget->setOSCPort(module->ip, module->rxPort, module->txPort);
		}
		addChild(oscConfigWidget);

		// Send switch
		math::Vec inpPos = mm2px(Vec(55, 14.5));
		addChild(createParamCentered<TL1105>(inpPos, module, PyladesModule::PARAM_SEND));
		addChild(createLightCentered<MediumLight<RedGreenBlueLight>>(inpPos, module, PyladesModule::LIGHT_SEND));

		// Receive switch
		inpPos = mm2px(Vec(80, 14.5));
		addChild(createParamCentered<TL1105>(inpPos, module, PyladesModule::PARAM_RECV));
		addChild(createLightCentered<MediumLight<RedGreenBlueLight>>(inpPos, module, PyladesModule::LIGHT_RECV));
	}

	void stepTransport() override {
		if (receiveTrigger.process(pylades->params[PyladesModule::PARAM_RECV].getValue() > 0.0f)) {
			pylades->receiving ^= true;
			pylades->receiverPower();
		}

		if (sendTrigger.process(pylades->params[PyladesModule::PARAM_SEND].getValue() > 0.0f)) {
			pylades->sending ^= true;
			pylades->senderPower();
		}
	}
};

}  // namespace Pylades
}  // namespace RSBATechModules

Model* modelPylades = createModel<RSBATechModules::Pylades::PyladesModule, RSBATechModules::Pylades::PyladesWidget>("Pylades");
