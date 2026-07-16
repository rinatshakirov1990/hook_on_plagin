!
! Instance selection dialog for panel_drawings.
!

(Dialog panel_drawings_instances
    (Components
        (Label                          panel_drawings_instruction)
        (List                           panel_drawings_instance_list)
        (SubLayout                      panel_drawings_button_layout)
    )

    (Resources
        (.Label                         "Select family instances")
        (.StartLocation                 5)
        (.DialogStyle                   2)
        (.Resizeable                    True)
        (.DefaultButton                 "panel_drawings_create")
        (panel_drawings_instruction.Label "Select the instances to draw.")
        (.Layout
            (Grid (Rows 0 1 0) (Cols 1)
                panel_drawings_instruction
                panel_drawings_instance_list
                panel_drawings_button_layout
            )
        )
    )
)

(Layout panel_drawings_button_layout
    (Components
        (PushButton                     panel_drawings_select_all)
        (PushButton                     panel_drawings_clear)
        (PushButton                     panel_drawings_create)
        (PushButton                     panel_drawings_cancel)
    )

    (Resources
        (panel_drawings_select_all.Label "Select all")
        (panel_drawings_clear.Label      "Clear")
        (panel_drawings_create.Label     "Create")
        (panel_drawings_cancel.Label     "Cancel")
        (panel_drawings_select_all.TopOffset 4)
        (panel_drawings_select_all.BottomOffset 4)
        (panel_drawings_clear.TopOffset  4)
        (panel_drawings_clear.BottomOffset 4)
        (panel_drawings_create.TopOffset 4)
        (panel_drawings_create.BottomOffset 4)
        (panel_drawings_cancel.TopOffset 4)
        (panel_drawings_cancel.BottomOffset 4)
        (.Layout
            (Grid (Rows 1) (Cols 1 1 1 1)
                panel_drawings_select_all
                panel_drawings_clear
                panel_drawings_create
                panel_drawings_cancel
            )
        )
    )
)
