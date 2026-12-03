extends Button

const CTRL_BORDER_STYLE := preload("res://assets/resources/ButtonNormal.tres")
const CTRL_BORDER_DISABLED_STYLE := preload("res://assets/resources/ButtonDisabled.tres")
const WND_BG_STYLE := preload("res://assets/resources/WndOuter.tres")

const STATE_BUTTON_BRIGHTENING_SCALE_FACTOR := 1.25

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

var _hovered := false

@onready var _font_size: float = get_theme_font_size("font_size", "Button")
@onready var _radius: float = _font_size / 2.0


func _ready() -> void:
	mouse_entered.connect(_on_mouse_entered)
	mouse_exited.connect(_on_mouse_exited)
	pressed.connect(_on_pressed)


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


func _draw() -> void:
	var center := Vector2(_radius, size.y * 0.5)

	var border := BORDER_COLOR
	if disabled:
		border = DISABLED_BORDER_COLOR
	elif _hovered:
		border = HOVER_BORDER_COLOR

	draw_circle(center, _radius, border)
	draw_circle(center, _radius - 1.0, WINDOW_BG_COLOR)
