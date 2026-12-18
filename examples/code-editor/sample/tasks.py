"""A tiny to-do list kept in memory."""
from dataclasses import dataclass, field

PRIORITIES = ("low", "normal", "high")


@dataclass
class Task:
    title: str
    priority: str = "normal"
    done: bool = False
    tags: list = field(default_factory=list)


class TaskList:
    def __init__(self):
        self.tasks = []

    def add(self, title, priority="normal", *tags):
        if priority not in PRIORITIES:
            raise ValueError("unknown priority: %s" % priority)
        task = Task(title, priority, tags=list(tags))
        self.tasks.append(task)
        return task

    def finish(self, title):
        for task in self.tasks:
            if task.title == title:
                task.done = True
                return True
        return False

    def open_tasks(self):
        # Highest priority first, then oldest first.
        rank = {name: i for i, name in enumerate(PRIORITIES)}
        waiting = [t for t in self.tasks if not t.done]
        return sorted(waiting, key=lambda t: -rank[t.priority])


if __name__ == "__main__":
    todo = TaskList()
    todo.add("Water the plants", "high", "home")
    todo.add("Read a chapter")
    todo.add("Fix the bike", "low", "outside")
    todo.finish("Read a chapter")
    for task in todo.open_tasks():
        print(f"[{task.priority:>6}] {task.title}")
