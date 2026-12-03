extends Control

# Got from IntroScreen::OnCredits
const UPPER_LINE := 79.0
const LOWER_LINE := 692.0
const SPLASH_HEIGHT := 768.0
const CREDIT_SIDE_PAD := 30.0

@export var menu_left := -1.0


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
