extends Button

# CUIStateButton with CUIRadioRepresenter

const CTRL_BORDER_STYLE := preload("res://assets/resources/ButtonNormal.tres")
const CTRL_BORDER_DISABLED_STYLE := preload("res://assets/resources/ButtonDisabled.tres")
const WND_BG_STYLE := preload("res://assets/resources/WndOuter.tres")

const STATE_BUTTON_BRIGHTENING_SCALE_FACTOR := 1.25

# compensate for baseline-vs-ink geometry
const TEXT_Y_ADJUST := 5.0

# amount to move clr in the direction of gray
const DISABLED_COLOR_GRAY_FACTOR := 0.75

const BORDER_COLOR := CTRL_BORDER_STYLE.border_color
const DISABLED_BORDER_COLOR := CTRL_BORDER_DISABLED_STYLE.border_color
const HOVER_BORDER_COLOR := Color(
	BORDER_COLOR.r * STATE_BUTTON_BRIGHTENING_SCALE_FACTOR,
	BORDER_COLOR.g * STATE_BUTTON_BRIGHTENING_SCALE_FACTOR,
	BORDER_COLOR.b * STATE_BUTTON_BRIGHTENING_SCALE_FACTOR,
	1
)
const WINDOW_BG_COLOR := Color(
	WND_BG_STYLE.bg_color.r, WND_BG_STYLE.bg_color.g, WND_BG_STYLE.bg_color.b, 1
)

# ClientUI::StateButtonColor()
const CHECKED_INSIDE_COLOR := Color(0, 127.0 / 255.0, 0, 1)

@export var checked := false
var _hovered := false
var _size_y := 0.0
var _caption := ""

@onready var _font_size: float = get_theme_font_size("font_size", "Button")
@onready var _radius: float = _font_size / 2.0
@onready var _text_x: float = _font_size * (1.0 + 0.5)


func _ready() -> void:
	_size_y = size.y
	# temporary not allow control to compress to zero
	custom_minimum_size.y = _size_y
	custom_minimum_size.x = size.x
	_caption = tr(text)
	text = ""


func _on_mouse_entered() -> void:
	if not disabled:
		$Rollover.play()
	_hovered = true
	queue_redraw()


func _on_mouse_exited() -> void:
	_hovered = false
	queue_redraw()


func _on_pressed() -> void:
	$Click.play()


# Analogue of GG::DisabledColor()
static func _disabled_color(clr: Color) -> Color:
	var retval := clr.lerp(DISABLED_BORDER_COLOR, DISABLED_COLOR_GRAY_FACTOR)
	retval.a = clr.a  # lerp() blends alpha too; GG::DisabledColor() keeps it.
	return retval


# Analogue of AdjustBrightness
# adjusts the intensity of the color up or down by \a amount units per color
# channel; leaves alpha unchanged if \a jointly_capped is true then, if the
# original \a amount would out any of the rgb channel values above 255,
# \a amount for all channels is reduced so that the highest resulting rgb
# channel value is 255. */
static func _adjust_brightness_i(color: Color, amount: int, jointly_capped: bool = false) -> Color:
	var amount_norm := float(amount) / 255.0

	if jointly_capped:
		var max_val := maxf(maxf(color.r, color.g), color.b)
		amount_norm = minf(amount_norm, 1.0 - max_val)

	return Color(
		clampf(color.r + amount_norm, 0.0, 1.0),
		clampf(color.g + amount_norm, 0.0, 1.0),
		clampf(color.b + amount_norm, 0.0, 1.0),
		color.a
	)


func _draw() -> void:
	var center := Vector2(_radius, size.y * 0.5)

	# CUIRadioRepresenter::Render().
	var color_to_use := _disabled_color(CHECKED_INSIDE_COLOR) if disabled else CHECKED_INSIDE_COLOR
	var border_color_to_use := BORDER_COLOR
	if disabled:
		border_color_to_use = DISABLED_BORDER_COLOR
	elif _hovered and not checked:
		border_color_to_use = HOVER_BORDER_COLOR

	# Outer ring: FlatCircle(bn_ul, bn_lr, GG::CLR_ZERO, border_color_to_use, 1)
	draw_circle(center, _radius, border_color_to_use)
	draw_circle(center, _radius - 1.0, WINDOW_BG_COLOR)

	if checked:
		var inside_color := color_to_use
		var outside_color := _adjust_brightness_i(color_to_use, 50)
		draw_circle(center, _radius - 2.0, outside_color)
		draw_circle(center, _radius - 4.0, inside_color)
	else:
		var inside_color := _adjust_brightness_i(border_color_to_use, -75)
		var outside_color := _adjust_brightness_i(inside_color, 40)
		draw_circle(center, _radius - 2.0, outside_color)
		draw_circle(center, _radius - 3.0, inside_color)

	if not _caption.is_empty():
		var font := get_theme_font("font", "Button")
		var text_top := _size_y * 0.5 + TEXT_Y_ADJUST
		draw_string(
			font,
			Vector2(_text_x, text_top),
			_caption,
			HORIZONTAL_ALIGNMENT_LEFT,
			-1.0,
			_font_size,
			Color(1, 1, 1)
		)
