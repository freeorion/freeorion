extends Control

# Got from IntroScreen::OnCredits
const UPPER_LINE := 79.0
const LOWER_LINE := 692.0
const SPLASH_HEIGHT := 768.0
const CREDIT_SIDE_PAD := 30.0
const SCROLL_MS_PER_PIXEL := 40.0
const SCROLL_SPEED := 1000.0 / SCROLL_MS_PER_PIXEL  # 25.0 px/s
const WHEEL_SCROLL := 2000.0
const WHEEL_STEP := WHEEL_SCROLL / SCROLL_MS_PER_PIXEL  # 50 pixels

@export var menu_left := -1.0

var _content_height := 0.0
var _scroll_offset := 0.0
var _exiting := false


func _ready() -> void:
	var viewport_size := get_viewport_rect().size
	var upper := floorf(UPPER_LINE * viewport_size.y / SPLASH_HEIGHT)
	var lower := floorf(LOWER_LINE * viewport_size.y / SPLASH_HEIGHT)
	position = Vector2(0.0, upper)
	size = Vector2(viewport_size.x, lower - upper)

	if menu_left < 0.0:
		menu_left = viewport_size.x * 0.75
	$Text.position = Vector2(CREDIT_SIDE_PAD, size.y * 0.5)
	$Text.size = Vector2(maxf(menu_left - CREDIT_SIDE_PAD, 1.0), 0.0)
	$Text.text = GlobalFreeOrionNode.get_credits_bbcode()
	_content_height = maxf($Text.get_content_height(), $Text.get_combined_minimum_size().y)

	get_viewport().size_changed.connect(_on_exit)
	set_process(true)


func _process(delta: float) -> void:
	_scroll_offset += SCROLL_SPEED * delta
	$Text.position.y = size.y * 0.5 - _scroll_offset
	if _content_height > 0.0 and _scroll_offset > _content_height + size.y * 0.5:
		_on_exit()


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			_scroll_offset = maxf(_scroll_offset - WHEEL_STEP, 0.0)
			$Text.position.y = size.y * 0.5 - _scroll_offset
			accept_event()
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			_scroll_offset += WHEEL_STEP
			$Text.position.y = size.y * 0.5 - _scroll_offset
			accept_event()
		elif event.button_index == MOUSE_BUTTON_LEFT:
			_on_exit()


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_ESCAPE:
		get_viewport().set_input_as_handled()
		_on_exit()


func _on_exit() -> void:
	if _exiting:
		return
	_exiting = true
	set_process(false)
	queue_free()
