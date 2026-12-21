---
name: ark-review
description: Revisión de eficiencia (RAM, flash, CPU, pintado TFT) para el firmware del Ark (Teensy 4.1). Usar SIEMPRE al escribir código de firmware, al integrar un pull request o al mergear un branch, antes de dar el trabajo por terminado. También cuando el usuario pida "revisar", "repasar eficiencia" o "/ark-review".
---

# Revisión de eficiencia del Ark

La lista de comprobación y las reglas están en un solo sitio: **`docs/desarrollo/politica.md`**. Léelo entero antes de revisar; la lista es la sección "Revisión de eficiencia".

## Cómo aplicarlo

1. Saca el diff a revisar:
   - Código propio: `git diff` (y `git diff --cached`).
   - Branch o PR: `git diff master...<branch>` (o `gh pr diff <n>`).
2. Revisa SOLO las líneas nuevas o cambiadas contra cada punto de la lista, y contra los "Principios" del mismo documento (unidades en la calle, pocas variables, nada en el `loop`).
3. Informa en forma de lista corta: `fichero:línea` — punto incumplido — arreglo propuesto. Si todo está bien, dilo en una línea.
4. Los arreglos en firmware: explicar primero y aplicarlos solo si el usuario lo aprueba (salvo que sea código que estás escribiendo tú en esta misma tarea).
5. Tras arreglar, compilar solo el env `teensy41` y comparar el uso de RAM1/RAM2/FLASH con el de antes.
6. Si el cambio toca una zona del código, comprueba que su mapa en `docs/mapa/` sigue siendo cierto.
