const DEFAULT_PLAN = {
  planName: 'Starter Strength Plan (Placeholder)',
  planId:   'default_plan',
  days: [
    {
      id:   'day_1',
      name: 'Day 1 — Upper Push',
      '30min': [
        { exercise: 'Push-ups',               sets: 3, targetReps: 12, targetWeight: 0,  unit: 'bw', notes: 'Controlled descent' },
        { exercise: 'Dumbbell Shoulder Press', sets: 3, targetReps: 10, targetWeight: 10, unit: 'kg' },
        { exercise: 'Tricep Dips',             sets: 3, targetReps: 10, targetWeight: 0,  unit: 'bw' },
      ],
      '45min': [
        { exercise: 'Push-ups',               sets: 4, targetReps: 15, targetWeight: 0,  unit: 'bw', notes: 'Controlled descent' },
        { exercise: 'Dumbbell Shoulder Press', sets: 4, targetReps: 10, targetWeight: 10, unit: 'kg' },
        { exercise: 'Incline Push-ups',        sets: 3, targetReps: 12, targetWeight: 0,  unit: 'bw' },
        { exercise: 'Tricep Dips',             sets: 3, targetReps: 12, targetWeight: 0,  unit: 'bw' },
        { exercise: 'Lateral Raises',          sets: 3, targetReps: 12, targetWeight: 5,  unit: 'kg' },
      ],
    },
    {
      id:   'day_2',
      name: 'Day 2 — Lower Body',
      '30min': [
        { exercise: 'Bodyweight Squats',  sets: 3, targetReps: 15, targetWeight: 0,  unit: 'bw' },
        { exercise: 'Romanian Deadlift',  sets: 3, targetReps: 10, targetWeight: 20, unit: 'kg' },
        { exercise: 'Walking Lunges',     sets: 3, targetReps: 12, targetWeight: 0,  unit: 'bw', notes: 'Each leg' },
      ],
      '45min': [
        { exercise: 'Goblet Squats',      sets: 4, targetReps: 12, targetWeight: 16, unit: 'kg' },
        { exercise: 'Romanian Deadlift',  sets: 4, targetReps: 10, targetWeight: 20, unit: 'kg' },
        { exercise: 'Walking Lunges',     sets: 3, targetReps: 12, targetWeight: 8,  unit: 'kg', notes: 'Each leg' },
        { exercise: 'Calf Raises',        sets: 3, targetReps: 20, targetWeight: 0,  unit: 'bw' },
        { exercise: 'Glute Bridges',      sets: 3, targetReps: 15, targetWeight: 0,  unit: 'bw' },
      ],
    },
    {
      id:   'day_3',
      name: 'Day 3 — Upper Pull',
      '30min': [
        { exercise: 'Dumbbell Rows',  sets: 3, targetReps: 10, targetWeight: 12, unit: 'kg', notes: 'Each arm' },
        { exercise: 'Face Pulls',     sets: 3, targetReps: 15, targetWeight: 10, unit: 'kg' },
        { exercise: 'Bicep Curls',    sets: 3, targetReps: 12, targetWeight: 8,  unit: 'kg' },
      ],
      '45min': [
        { exercise: 'Pull-ups (or assisted)', sets: 4, targetReps: 8,  targetWeight: 0,  unit: 'bw' },
        { exercise: 'Dumbbell Rows',          sets: 4, targetReps: 10, targetWeight: 12, unit: 'kg', notes: 'Each arm' },
        { exercise: 'Face Pulls',             sets: 3, targetReps: 15, targetWeight: 10, unit: 'kg' },
        { exercise: 'Hammer Curls',           sets: 3, targetReps: 12, targetWeight: 8,  unit: 'kg' },
        { exercise: 'Rear Delt Fly',          sets: 3, targetReps: 12, targetWeight: 6,  unit: 'kg' },
      ],
    },
  ],
};

export default DEFAULT_PLAN;
