class_name CUIButton
extends Button


func set_click_sound(stream: Resource) -> void:
	$Click.stream = stream


func _on_mouse_entered() -> void:
	if not disabled:
		$Rollover.play()


func _on_pressed() -> void:
	$Click.play()
