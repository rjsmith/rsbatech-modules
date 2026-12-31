#pragma once

namespace TheModularMind {

struct OscelotTextField : LedDisplayTextField {
	float textSize = 14.f;
	const static unsigned int defaultMaxTextLength = 5;
	unsigned int maxTextLength;
	NVGcolor bgColor;
	bool isFocused = false;
	bool doubleClick = false;
	/** How far the text is scrolled left, in pixels, so that the cursor stays in view while editing. */
	float scroll = 0.f;
	/** The width given to Blendish, wider than any text, so a long text scrolls instead of wrapping. */
	const float TEXT_WIDTH = 10000.f;

	OscelotTextField() {
		maxTextLength = defaultMaxTextLength;
		textOffset = math::Vec(-0.4f, -2.1f);
		color = nvgRGB(0xfe, 0xff, 0xe0);
		bgColor = color::BLACK;
		bgColor.a = 0.3;
		fontPath = asset::plugin(pluginInstance, "res/fonts/RobotoMono-Medium.ttf");
	}

	void draw(const DrawArgs& args) override {
		// Background
		if (bgColor.a > 0.0) {
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 5.0);
			nvgFillColor(args.vg, bgColor);
			nvgFill(args.vg);
		}

		Widget::draw(args);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			nvgScissor(args.vg, RECT_ARGS(args.clipBox));

			std::shared_ptr<window::Font> font = APP->window->loadFont(fontPath);
			// Text
			if (font->handle >= 0) {
				bndSetFont(font->handle);

				NVGcolor highlightColor = color;
				highlightColor.a = 0.5;
				color.a = 0.9;
				int begin = std::min(cursor, selection);
				bool selected = (this == APP->event->selectedWidget);
				int end = selected ? std::max(cursor, selection) : -1;
				updateScroll(args.vg, font->handle, selected);
				bndIconLabelCaret(args.vg, textOffset.x - scroll, textOffset.y, TEXT_WIDTH, box.size.y - 2 * textOffset.y, -1, color, textSize, text.c_str(),
				                  highlightColor, begin, end);

				bndSetFont(APP->window->uiFont->handle);
			}
			nvgResetScissor(args.vg);
		}
	}

	// Scrolls just enough to show the cursor; back to the start when the field is not being edited.
	void updateScroll(NVGcontext* vg, int fontHandle, bool selected) {
		if (!selected) {
			scroll = 0.f;
			return;
		}
		nvgFontFaceId(vg, fontHandle);
		nvgFontSize(vg, textSize);
		int c = clamp(cursor, 0, (int) text.size());
		float caretX = c > 0 ? nvgTextBounds(vg, 0.f, 0.f, text.c_str(), text.c_str() + c, NULL) : 0.f;
		float visible = box.size.x - 2 * textOffset.x - 2 * BND_TEXT_RADIUS; // Blendish pads the text on both sides
		if (caretX - scroll > visible) scroll = caretX - visible;
		if (caretX < scroll) scroll = caretX;
		if (scroll < 0.f) scroll = 0.f;
	}

	int getTextPosition(math::Vec mousePos) override {
		std::shared_ptr<window::Font> font = APP->window->loadFont(fontPath);
		if (!font || font->handle < 0) return LedDisplayTextField::getTextPosition(mousePos);
		bndSetFont(font->handle);
		int textPos = bndIconLabelTextPosition(APP->window->vg, textOffset.x - scroll, textOffset.y, TEXT_WIDTH, box.size.y - 2 * textOffset.y, -1, textSize,
		                                       text.c_str(), mousePos.x, mousePos.y);
		bndSetFont(APP->window->uiFont->handle);
		return textPos;
	}

	void onSelect(const event::Select& e) override {
		isFocused = true;
		e.consume(this);
	}

	void onDeselect(const event::Deselect& e) override {
		isFocused = false;
		LedDisplayTextField::setText(TextField::text);
		e.consume(NULL);
	}

	void onAction(const event::Action& e) override {
		// this gets fired when the user types 'enter'
		event::Deselect eDeselect;
		onDeselect(eDeselect);
		APP->event->selectedWidget = NULL;
		e.consume(NULL);
	}

	void onDoubleClick(const event::DoubleClick& e) override { doubleClick = true; }

	void onButton(const event::Button& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_RELEASE) {
			if (doubleClick) {
				doubleClick = false;
				selectAll();
			}
		}
		LedDisplayTextField::onButton(e);
	}

	void onSelectText(const event::SelectText& e) override {
		if (TextField::text.size() < maxTextLength || cursor != selection) {
			LedDisplayTextField::onSelectText(e);
		} else {
			e.consume(NULL);
		}
	}
};

struct OscelotTextLabel : ui::Label {
	float textSize = 8.f;
	bool drawBackground = true;
	NVGcolor color;
	NVGcolor bgColor;

	OscelotTextLabel() {
		color = nvgRGB(0xfe, 0xff, 0xe0);
		bgColor = color::WHITE;
		color.a = 0.9;
		bgColor.a = 0.05;
	}

	void drawLabel(const DrawArgs& args, float x0, float y0, float w, const char* label, int size) {
		float constexpr padMargin = 3;
		nvgBeginPath(args.vg);

		nvgFontSize(args.vg, size);
		nvgTextAlign(args.vg, NVG_ALIGN_TOP | NVG_ALIGN_CENTER);
		nvgFillColor(args.vg, color);
		nvgText(args.vg, x0 + w / 2, y0, label, NULL);

		if (drawBackground) {
			float bounds[4];
			nvgTextBounds(args.vg, x0 + w / 2, y0, label, NULL, bounds);
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, 2 * padMargin, bounds[1] - (padMargin / 2.0), w - 4 * padMargin, 3 * (bounds[3] - bounds[1] + padMargin), 5.0);
			nvgFillColor(args.vg, bgColor);
			nvgFill(args.vg);
		}
	}

	void draw(const DrawArgs& args) override { drawLabel(args, 0.f, box.size.y, box.size.x, text.c_str(), textSize); }
};

}  // namespace TheModularMind